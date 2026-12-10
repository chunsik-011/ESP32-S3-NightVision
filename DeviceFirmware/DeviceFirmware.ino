#include <Arduino.h>
#include <esp_timer.h>
#include <Preferences.h>

#include "NV_Config.h"
#include "NV_CameraAdapter.h"
#include "NV_DisplayAdapter.h"
#include "NV_FrameStats.h"
#include "NV_VideoCore.h"
#include "NV_WireColor.h"
#include "NV_RenderRow.h"

#if NV_DISPLAY_TARGET == 0
nv::St7789Display display;
#elif NV_DISPLAY_TARGET == 1
nv::Gc9a01Display display;
#else
#error "NV_DISPLAY_TARGET must be 0 (ST7789) or 1 (GC9A01)"
#endif

bool whitePhosphorMode = NV_WHITE_PHOSPHOR != 0;
Preferences rotationPreferences;
bool rotationStorageReady = false;
uint8_t screenRotation = nv::cfg::kImageRotation;
alignas(4) DMA_ATTR uint16_t colorBlocks[2][nv::cfg::kMaxRgb444PixelsPerBlock];
DRAM_ATTR uint16_t color444[256];
DRAM_ATTR uint16_t color444Dither[256][16];

DRAM_ATTR uint8_t circleLeft[nv::cfg::kImageSize];
DRAM_ATTR uint8_t circleRight[nv::cfg::kImageSize];
nv::TransferBlock transferBlocks[nv::cfg::kBlockCount];
uint32_t lcdPixelsPerFrame = 0;
// Allocated only while a capture is being transmitted. UART never owns a camera buffer.
uint8_t *shotBuffer = nullptr;
size_t shotLength = 0, shotSent = 0;

void pumpScreenshot() {
  if (!shotBuffer) return;
  const int available = Serial.availableForWrite();
  if (available <= 0) return;
  const size_t remaining = shotLength - shotSent;
  const size_t chunk = remaining < (size_t)available ? remaining : (size_t)available;
  shotSent += Serial.write(shotBuffer + shotSent, chunk);
  if (shotSent == shotLength) {
    free(shotBuffer);
    shotBuffer = nullptr;
    shotLength = shotSent = 0;
  }
}

void initCircularMask() {
  nv::buildCircularMask(nv::cfg::kImageSize, circleLeft, circleRight);
}

void initColorTables() {
  nv::buildColorTables(whitePhosphorMode, color444, color444Dither);
  for (unsigned g = 0; g < 256; ++g) {
    color444[g] = nv::rgb444ToWire565(color444[g]);
    for (unsigned p = 0; p < 16; ++p)
      color444Dither[g][p] = nv::rgb444ToWire565(color444Dither[g][p]);
  }
}

void initTransferPlan() {
  lcdPixelsPerFrame = nv::buildTransferPlan(
      nv::cfg::kImageSize, nv::cfg::kBlockLines, circleLeft, circleRight,
      transferBlocks, nv::cfg::kBlockCount);
}

#include "Manager.h"
#include "Neon.h"
void sendScreenshotFrame(const camera_fb_t *frame, int cropX, int cropY,
                         int sourcePixelBytes, float fps) {
  if (shotBuffer) return;
  constexpr size_t imageBytes = nv::cfg::kImageSize * nv::cfg::kImageSize;
  shotBuffer = static_cast<uint8_t *>(ps_malloc(imageBytes + 96));
  if (!shotBuffer) { Serial.println("SHOT_ERROR allocation"); return; }
  const int headerBytes = snprintf(reinterpret_cast<char *>(shotBuffer), 80,
      "NVSHOT1,%d,%d,%u,%u\n", nv::cfg::kDisplayWidth, nv::cfg::kDisplayHeight,
      (unsigned)(fps + 0.5f), whitePhosphorMode ? 1U : 0U);
  size_t position = static_cast<size_t>(headerBytes);
  for (int y = 0; y < nv::cfg::kImageSize; ++y) {
    const uint8_t *source = frame->buf +
        ((cropY + y) * frame->width + cropX) * sourcePixelBytes;
    for (int x = 0; x < nv::cfg::kImageSize; ++x)
      shotBuffer[position++] = source[x * sourcePixelBytes];
  }
  static const char endMarker[] = "\nNVSHOT_END\n";
  memcpy(shotBuffer + position, endMarker, sizeof(endMarker) - 1);
  shotLength = position + sizeof(endMarker) - 1;
  shotSent = 0;

}

void setup() {
  Serial.setTxBufferSize(1024);
  Serial.begin(115200);
  delay(200);
  rotationStorageReady = rotationPreferences.begin("nightvision", false);
  if (rotationStorageReady) {
    const uint8_t saved = rotationPreferences.getUChar("rotation", nv::cfg::kImageRotation);
    if (saved < 4) screenRotation = saved;
  }
  Serial.printf("ROTATION_RESTORE=%u storage=%u\n", screenRotation, rotationStorageReady);

  if (!display.begin(whitePhosphorMode)) display.fatal("DISPLAY ERROR");
  if (!display.setScreenRotation(screenRotation)) display.fatal("ROTATION ERROR");

  initCircularMask();
  initColorTables();
  if (!display.initializeFpsOverlay()) display.fatal("FPS BUFFER ERROR");
  display.updateFpsOverlay(0.0f);
#if NV_DISPLAY_TARGET == 1 && NV_DISPLAY_DIAGNOSTIC_ONLY
  display.runDiagnosticScreen();
  while (true) delay(1000);
#endif
  initTransferPlan();

  const nv::CameraInitResult camera = nv::initializeCamera();
  if (!camera.ok) display.fatal(camera.reason, camera.error);
  display.setRgb444Input();
  manager::begin();
  Serial.printf("RENDER CPU=%luMHz SPI=%luHz pixels=%lu bytes=%lu\n",
                (unsigned long)getCpuFrequencyMhz(),
                (unsigned long)nv::cfg::kGc9a01SpiHz,
                (unsigned long)lcdPixelsPerFrame,
                (unsigned long)(lcdPixelsPerFrame * 2U));
}

void loop() {
  static uint64_t reportStartedUs = esp_timer_get_time();
  static uint64_t previousDisplayDoneUs = 0;
  static uint64_t previousCameraStampUs = 0;
  static uint64_t acquireSumUs = 0;
  static uint64_t cameraIntervalSumUs = 0;
  static uint64_t grayAccessSumUs = 0;
  static uint64_t convertSumUs = 0;
  static uint64_t lcdSumUs = 0;
  static uint64_t overlaySumUs = 0;
  static uint64_t totalSumUs = 0;
  static uint32_t cameraIntervals = 0;
  static uint32_t frames = 0;
  static float fps = 0.0f;
  static bool screenshotRequested = false;
  static uint64_t previousLogCostUs = 0;
  static nv::FrameIntervalStats frameIntervals;
  static uint32_t nullFrames = 0, badFrames = 0, recoveryAttempts = 0;
  static uint32_t consecutiveErrors = 0;
  static uint64_t lastRecoveryUs = 0;
  static uint64_t acquireMaxUs = 0;
  static uint32_t slowIntervals = 0;
  static bool cameraReady = true;

  pumpScreenshot();
  manager::poll();
  const bool showHud = manager::connected && manager::hud && manager::lastHeading &&
                       millis()-manager::lastHeading < 2500;
  const uint32_t until = manager::showPinUntil.load();
  const bool showPin = until && (int32_t)(until - millis()) > 0;
  while (Serial.available() > 0) {
    const int command = Serial.read();
    if (!shotBuffer && (command == 'C' || command == 'c')) screenshotRequested = true;
  }

  const uint64_t frameStartedUs = esp_timer_get_time();
  const uint64_t acquireStartedUs = esp_timer_get_time();
  camera_fb_t *frame = cameraReady ? esp_camera_fb_get() : nullptr;
  const uint64_t acquireUs = esp_timer_get_time() - acquireStartedUs;
  acquireSumUs += acquireUs;
  if (acquireUs > acquireMaxUs) acquireMaxUs = acquireUs;
  if (!frame) {
    ++nullFrames;
    ++consecutiveErrors;
  }
  if (frame && ((frame->format != PIXFORMAT_GRAYSCALE && frame->format != PIXFORMAT_YUV422) ||
      frame->width < nv::cfg::kImageSize || frame->height < nv::cfg::kImageSize ||
      !frame->buf || frame->len < (size_t)frame->width * frame->height *
          (frame->format == PIXFORMAT_YUV422 ? 2U : 1U))) {
    esp_camera_fb_return(frame);
    frame = nullptr;
    ++badFrames;
    ++consecutiveErrors;
  }
  if (!frame) {
    // Preserve last good image; never retry initialization in a tight loop.
    if (consecutiveErrors >= 3 &&
        esp_timer_get_time() - lastRecoveryUs >= 5000000ULL) {
      // Complete an active binary stream before camera initialization logs.
      if (shotBuffer) { delay(10); return; }
      lastRecoveryUs = esp_timer_get_time();
      ++recoveryAttempts;
      esp_camera_deinit();
      const nv::CameraInitResult result = nv::initializeCamera();
      cameraReady = result.ok;
      Serial.printf("RECOVERY attempt=%lu ok=%u error=%d\n",
                    (unsigned long)recoveryAttempts, result.ok, result.error);
      if (result.ok) consecutiveErrors = 0;
    }
    delay(10);
    return;
  }
  consecutiveErrors = 0;

  const uint64_t cameraStampUs =
      (uint64_t)frame->timestamp.tv_sec * 1000000ULL + frame->timestamp.tv_usec;
  if (previousCameraStampUs != 0 && cameraStampUs > previousCameraStampUs) {
    cameraIntervalSumUs += cameraStampUs - previousCameraStampUs;
    ++cameraIntervals;
  }
  previousCameraStampUs = cameraStampUs;

  const int sourcePixelBytes = frame->format == PIXFORMAT_YUV422 ? 2 : 1;
  const uint64_t grayAccessStartedUs = esp_timer_get_time();
  const int cropX = (frame->width - nv::cfg::kImageSize) / 2;
  const int cropY = (frame->height - nv::cfg::kImageSize) / 2;
  grayAccessSumUs += esp_timer_get_time() - grayAccessStartedUs;
  if (screenshotRequested) {
    screenshotRequested = false;
    sendScreenshotFrame(frame, cropX, cropY, sourcePixelBytes, fps);
  }

  // Preserve row order; the display controller applies the configured rotation.
  const bool copying=!showPin && capture::startFrame();
  display.startFrame();
  unsigned bufferIndex = 0;
  for (int b = 0; b < nv::cfg::kBlockCount; ++b) {
    uint16_t *colorBlock = colorBlocks[bufferIndex];
    const int blockY = b * nv::cfg::kBlockLines;
    const int lines = min(nv::cfg::kBlockLines, nv::cfg::kImageSize - blockY);
    const int left = transferBlocks[b].left;
    const int width = transferBlocks[b].width;
    if (!width) continue;
    const uint64_t convertStartedUs = esp_timer_get_time();
    for (int line = 0; line < lines; ++line) {
      const int y = blockY + line;
      uint16_t *destination = colorBlock + line * width;
      const int circleStart = circleLeft[y];
      const int circleEnd = circleRight[y];
      if (circleStart > circleEnd) {
        memset(destination, 0, width * sizeof(uint16_t));
        continue;
      }
      memset(destination, 0, (circleStart - left) * sizeof(uint16_t));
      uint16_t *out = destination + circleStart - left;
      const uint8_t *source = frame->buf +
          ((cropY + y) * frame->width + cropX + circleStart) * sourcePixelBytes;
      const int count = circleEnd - circleStart + 1;
      if(manager::funMode){
        const uint8_t *above=y ? source-frame->width*sourcePixelBytes : source;
        neon::row(source,above,sourcePixelBytes,count,out);
      } else nv::renderRow(source, sourcePixelBytes, count, circleStart, y,
                    color444, color444Dither, NV_VERTICAL_LINE_FILTER != 0,
                    NV_RGB444_ORDERED_DITHER != 0, out);
      if (showHud && y >= 24 && y < 40)
        for (int x=max(circleStart,72); x<=min(circleEnd,167); ++x)
          if (manager::marks.getPixel(x-72,y-24)) destination[x-left]=__builtin_bswap16(0xA796);
      if (showPin && y>=108 && y<118)
        for(int x=max(circleStart,78); x<=min(circleEnd,161); ++x)
          destination[x-left]=manager::pairing.getPixel(x-78,y-108)?0xffff:0;
      if (manager::fps && y >= nv::cfg::kFpsLabelLocalY &&
          y < nv::cfg::kFpsLabelLocalY + nv::cfg::kFpsLabelBoxHeight) {
        const int first = max(circleStart, nv::cfg::kFpsLabelLocalX);
        const int last = min(circleEnd + 1,
            nv::cfg::kFpsLabelLocalX + nv::cfg::kFpsLabelBoxWidth);
        for (int x = first; x < last; ++x)
          destination[x - left] = display.fpsGlyphPixel(
              x - nv::cfg::kFpsLabelLocalX, y - nv::cfg::kFpsLabelLocalY)
              ? color444[255] : 0;
      }
      out += count;
      memset(out, 0, (left + width - circleEnd - 1) * sizeof(uint16_t));
    }

    if(copying) for(int row=0;row<lines;++row)
      memcpy(capture::pixels+((blockY+row)*240+left)*2,colorBlock+row*width,width*2);
    const uint32_t pixelCount = width * lines;

    convertSumUs += esp_timer_get_time() - convertStartedUs;
    const uint64_t lcdStartedUs = esp_timer_get_time();
    if (!display.writeWireRgb565(nv::cfg::kImageX + left, blockY,
                                   width, lines, colorBlock, pixelCount)) {
      display.fatal("LCD BLOCK ERROR");
    }
    lcdSumUs += esp_timer_get_time() - lcdStartedUs;
    bufferIndex ^= 1;
  }
  const uint64_t finalWaitStartedUs = esp_timer_get_time();
  display.endFrame();
  if(copying) capture::finishFrame();
  lcdSumUs += esp_timer_get_time() - finalWaitStartedUs;
  const uint64_t displayDoneUs = esp_timer_get_time();
  if (previousDisplayDoneUs != 0) {
    const uint64_t intervalUs = displayDoneUs - previousDisplayDoneUs;
    frameIntervals.record(intervalUs);
    if (intervalUs > 33334) ++slowIntervals;
  }
  previousDisplayDoneUs = displayDoneUs;
  esp_camera_fb_return(frame);

  ++frames;
  totalSumUs += esp_timer_get_time() - frameStartedUs;

  const uint64_t nowUs = esp_timer_get_time();
  const uint64_t reportElapsedUs = nowUs - reportStartedUs;
  if (reportElapsedUs >= 1000000ULL) {
    fps = frames * 1000000.0f / reportElapsedUs;
    const uint64_t overlayStartedUs = esp_timer_get_time();
    display.updateFpsOverlay(fps);  // RAM-only; the next image frame displays it.
    overlaySumUs += esp_timer_get_time() - overlayStartedUs;
    const float cameraFps = cameraIntervals
        ? 1000000.0f / ((float)cameraIntervalSumUs / cameraIntervals) : 0.0f;
    display.drawModeMarker(whitePhosphorMode);

    const uint64_t statsStartedUs = esp_timer_get_time();
    const nv::FrameIntervalSummary interval = frameIntervals.summarize();
    const uint64_t statsCostUs = esp_timer_get_time() - statsStartedUs;
    const double frameDivisor = frames ? frames : 1;
    const uint64_t logStartedUs = esp_timer_get_time();
    if (!shotBuffer) Serial.printf(
        "BENCH n=%lu CameraInterval=%.2fms AcquireWait=%.2fms "
        "GrayAccess=%.3fms Convert=%.2fms LCD=%.2fms Overlay=%.2fms "
        "Total=%.2fms DeliveredCameraFPS=%.1f DisplayFPS=%.1f "
        "FrameInt[n=%u avg=%.2f p95=%.2f p99=%.2f max=%.2f jitter=%.2fms ovf=%u] "
        "Stats=%.3fms LogPrev=%.3fms AcquireMax=%.2fms Slow33=%lu "
        "Null=%lu Bad=%lu Recover=%lu Heap=%lu MinHeap=%lu\n",
        (unsigned long)frames,
        cameraIntervals ? (double)cameraIntervalSumUs / cameraIntervals / 1000.0 : 0.0,
        (double)acquireSumUs / frameDivisor / 1000.0,
        (double)grayAccessSumUs / frameDivisor / 1000.0,
        (double)convertSumUs / frameDivisor / 1000.0,
        (double)lcdSumUs / frameDivisor / 1000.0,
        (double)overlaySumUs / frameDivisor / 1000.0,
        (double)totalSumUs / frameDivisor / 1000.0,
        cameraFps, fps, (unsigned)interval.samples,
        interval.meanUs / 1000.0, interval.p95Us / 1000.0,
        interval.p99Us / 1000.0, interval.maxUs / 1000.0,
        interval.jitterStdDevUs / 1000.0, interval.overflow ? 1U : 0U,
        statsCostUs / 1000.0, previousLogCostUs / 1000.0,
        acquireMaxUs / 1000.0, (unsigned long)slowIntervals,
        (unsigned long)nullFrames, (unsigned long)badFrames,
        (unsigned long)recoveryAttempts, (unsigned long)ESP.getFreeHeap(),
        (unsigned long)ESP.getMinFreeHeap());
    previousLogCostUs = esp_timer_get_time() - logStartedUs;

    acquireSumUs = cameraIntervalSumUs = grayAccessSumUs = 0;
    convertSumUs = lcdSumUs = overlaySumUs = totalSumUs = 0;
    acquireMaxUs = 0;
    slowIntervals = 0;
    cameraIntervals = 0;
    frames = 0;
    frameIntervals.reset();
    reportStartedUs = nowUs;
  }
}




