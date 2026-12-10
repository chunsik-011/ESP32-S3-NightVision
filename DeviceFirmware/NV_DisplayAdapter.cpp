#include "NV_DisplayAdapter.h"

#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <Adafruit_GC9A01A.h>

#include "NV_Config.h"
#include "NV_LcdDma.h"

namespace nv {
namespace {
Adafruit_ST7789 tft(&SPI, cfg::kLcdCs, cfg::kLcdDc, cfg::kLcdRst);
Adafruit_GC9A01A roundTft(&SPI, cfg::kLcdDc, cfg::kLcdCs, cfg::kLcdRst);
GFXcanvas1 fpsCanvas(cfg::kFpsLabelBoxWidth, cfg::kFpsLabelBoxHeight);

void setLcdPixelFormat(uint8_t format) {
  SPI.beginTransaction(SPISettings(cfg::kLcdSpiHz, MSBFIRST, SPI_MODE0));
  digitalWrite(cfg::kLcdCs, LOW);
  digitalWrite(cfg::kLcdDc, LOW);
  SPI.transfer(0x3A);  // COLMOD
  digitalWrite(cfg::kLcdDc, HIGH);
  SPI.transfer(format);
  digitalWrite(cfg::kLcdCs, HIGH);
  SPI.endTransaction();
}

void fatalOnPanel(const char *message, esp_err_t error) {
  tft.setRotation(1);
  Serial.print("FATAL: ");
  Serial.print(message);
  if (error != ESP_OK) Serial.printf(" (0x%08lX)", (unsigned long)error);
  Serial.println();
  tft.fillScreen(ST77XX_BLACK);
  tft.setTextColor(ST77XX_RED);
  tft.setTextSize(2);
  tft.setCursor(8, 10);
  tft.println(message);
  if (error != ESP_OK) {
    tft.setTextSize(1);
    tft.print("error: 0x");
    tft.println((uint32_t)error, HEX);
  }
}

uint16_t rgb444To565(uint16_t rgb444) {
  const uint16_t r = (rgb444 >> 8) & 0x0FU;
  const uint16_t g = (rgb444 >> 4) & 0x0FU;
  const uint16_t b = rgb444 & 0x0FU;
  return (uint16_t)(((r * 31U / 15U) << 11) |
                    ((g * 63U / 15U) << 5) | (b * 31U / 15U));
}
}  // namespace

bool St7789Display::begin(bool whitePhosphor) {
  SPI.begin(cfg::kLcdSclk, -1, cfg::kLcdMosi, cfg::kLcdCs);
  tft.init(cfg::kTftNativeWidth, cfg::kTftNativeHeight);
  tft.setRotation(1);
  tft.setSPISpeed(cfg::kLcdSpiHz);
  tft.fillScreen(ST77XX_BLACK);
  tft.setTextColor(whitePhosphor ? ST77XX_WHITE : ST77XX_GREEN);
  tft.setTextSize(2);
  tft.setCursor(62, 108);
  tft.print("Starting camera");
  begun_ = true;
  return true;
}

bool St7789Display::initializeFpsOverlay() {
  return fpsCanvas.getBuffer() != nullptr;
}

void St7789Display::updateFpsOverlay(float fps) {
  char label[8];
  snprintf(label, sizeof(label), "%2d FPS", (int)(fps + 0.5f));
  fpsCanvas.fillScreen(0);
  fpsCanvas.setTextSize(1);
  fpsCanvas.setTextColor(1);
  fpsCanvas.setCursor(2, 1);
  fpsCanvas.print(label);
}

bool St7789Display::fpsGlyphPixel(int x, int y) const {
  if (x < 0 || y < 0 || x >= cfg::kFpsLabelBoxWidth ||
      y >= cfg::kFpsLabelBoxHeight) return false;
  return fpsCanvas.getPixel(x, y);
}

void St7789Display::setRgb444Input() {
  if (!begun_) return;
  tft.fillScreen(ST77XX_BLACK);
  tft.setRotation(cfg::kImageRotation);
  setLcdPixelFormat(0x03);
}

void St7789Display::startFrame() {
  if (begun_) tft.startWrite();
}

bool St7789Display::writePackedRgb444(int x, int y, int width, int height,
                                      const uint8_t *bytes, size_t byteCount) {
  if (!begun_ || !bytes || width <= 0 || height <= 0 || byteCount == 0) return false;
  tft.setAddrWindow(x, y, width, height);
  digitalWrite(cfg::kLcdDc, HIGH);
  SPI.writeBytes(const_cast<uint8_t *>(bytes), byteCount);
  return true;
}

void St7789Display::endFrame() {
  if (begun_) tft.endWrite();
}

void St7789Display::drawModeMarker(bool whitePhosphor) {
  if (!begun_) return;
  tft.setRotation(1);
  tft.fillRect(0, 0, cfg::kImageX, 13, ST77XX_BLACK);
  tft.setCursor(2, 2);
  tft.setTextSize(1);
  tft.setTextColor(whitePhosphor ? ST77XX_WHITE : ST77XX_GREEN);
  tft.print(whitePhosphor ? 'W' : 'G');
  tft.setRotation(cfg::kImageRotation);
}

[[noreturn]] void St7789Display::fatal(const char *message, esp_err_t error) const {
  fatalOnPanel(message, error);
  while (true) delay(1000);
}

bool Gc9a01Display::begin(bool whitePhosphor) {
  // Assign the existing ESP32-S3 pin mapping first; the Adafruit driver then
  // initializes the GC9A01 controller through this same SPI peripheral.
  SPI.begin(cfg::kLcdSclk, -1, cfg::kLcdMosi, cfg::kLcdCs);
  roundTft.begin(cfg::kGc9a01SpiHz);
  roundTft.setRotation(cfg::kImageRotation);
  roundTft.fillScreen(0x0000);
  roundTft.setTextColor(whitePhosphor ? 0xFFFF : 0x07E0);
  roundTft.setTextSize(2);
  roundTft.setCursor(28, 108);
  roundTft.print("Starting camera");
  begun_ = true;
  return true;
}

bool Gc9a01Display::initializeFpsOverlay() {
  return fpsCanvas.getBuffer() != nullptr;
}

void Gc9a01Display::updateFpsOverlay(float fps) {
  char fpsLabel[16], msLabel[16];
  // Reciprocal of the measured display rate, not camera-to-screen latency.
  if (fps > 0.0f && fps <= 999.0f && 1000.0f / fps < 9999.5f) {
    snprintf(fpsLabel, sizeof(fpsLabel), "%02dfps", (int)(fps + 0.5f));
    snprintf(msLabel, sizeof(msLabel), "%02dms", (int)(1000.0f / fps + 0.5f));
  } else {
    snprintf(fpsLabel, sizeof(fpsLabel), "--fps");
    snprintf(msLabel, sizeof(msLabel), "--ms");
  }
  fpsCanvas.fillScreen(0);
  fpsCanvas.setTextSize(1);
  fpsCanvas.setTextColor(1);
  fpsCanvas.setTextWrap(false);
  fpsCanvas.setCursor(max(0, (cfg::kFpsLabelBoxWidth - (int)strlen(fpsLabel) * 6) / 2), 1);
  fpsCanvas.print(fpsLabel);
  fpsCanvas.setCursor(max(0, (cfg::kFpsLabelBoxWidth - (int)strlen(msLabel) * 6) / 2), 11);
  fpsCanvas.print(msLabel);
}

bool Gc9a01Display::fpsGlyphPixel(int x, int y) const {
  if (x < 0 || y < 0 || x >= cfg::kFpsLabelBoxWidth ||
      y >= cfg::kFpsLabelBoxHeight) return false;
  return fpsCanvas.getPixel(x, y);
}

void Gc9a01Display::setRgb444Input() {
  if (begun_) roundTft.fillScreen(0x0000);
#if NV_LCD_DMA
  const esp_err_t error = beginLcdDma();
  if (error != ESP_OK) {
    Serial.printf("LCD_DMA_INIT_ERROR=%d\n", error);
    while (true) delay(1000);
  }
  Serial.println("LCD_DMA=ON buffers=2 host=SPI2");
#endif
}

void Gc9a01Display::startFrame() {
  if (begun_ && !lcdDmaActive()) roundTft.startWrite();
}

bool Gc9a01Display::writePackedRgb444(int x, int y, int width, int height,
                                      const uint8_t *bytes, size_t byteCount) {
  if (!begun_ || !bytes || width <= 0 || height <= 0) return false;
  const size_t pixelCount = (size_t)width * (size_t)height;
  const size_t expectedBytes = (pixelCount * 3U + 1U) / 2U;
  if (byteCount != expectedBytes) return false;
  if (pixelCount > cfg::kMaxRgb444PixelsPerBlock) return false;
  // RGB444 stream is tightly packed, MSB first, two pixels per 3 bytes.
  // Expand directly to GC9A01's verified RGB565 serial pixel format.
  static uint16_t rgb565[cfg::kMaxRgb444PixelsPerBlock];
  size_t in = 0;
  for (size_t i = 0; i + 1U < pixelCount; i += 2U) {
    const uint8_t a = bytes[in++];
    const uint8_t b = bytes[in++];
    const uint8_t c = bytes[in++];
    const uint16_t first = (uint16_t)(((uint16_t)(a & 0xF0U) << 4) |
                                      ((uint16_t)(a & 0x0FU) << 4) |
                                      (b >> 4));
    const uint16_t second = (uint16_t)(((uint16_t)(b & 0x0FU) << 8) | c);
    rgb565[i] = rgb444To565(first);
    rgb565[i + 1U] = rgb444To565(second);
  }
  if (pixelCount & 1U) {
    const uint8_t a = bytes[in++];
    const uint8_t b = bytes[in++];
    const uint16_t last = (uint16_t)(((uint16_t)(a & 0xF0U) << 4) |
                                     ((uint16_t)(a & 0x0FU) << 4) |
                                     (b >> 4));
    rgb565[pixelCount - 1U] = rgb444To565(last);
  }
  if (in != byteCount) return false;
  roundTft.setAddrWindow(x, y, width, height);
  roundTft.writePixels(rgb565, pixelCount, true);
  return true;
}

bool Gc9a01Display::writeWireRgb565(int x, int y, int width, int height,
                                   uint16_t *pixels, size_t count) {
  if (!begun_ || !pixels || x < 0 || y < 0 || width <= 0 || height <= 0 ||
      x + width > 240 || y + height > 240 ||
      count != static_cast<size_t>(width) * height ||
      count > cfg::kMaxRgb444PixelsPerBlock) return false;
  if (lcdDmaActive()) return queueLcdDma(x, y, width, height, pixels, count) == ESP_OK;
  roundTft.setAddrWindow(x, y, width, height);
  roundTft.writePixels(pixels, count, true, true);
  return true;
}

void Gc9a01Display::endFrame() {
  if (lcdDmaActive()) {
    const esp_err_t error = finishLcdDma();
    if (error != ESP_OK) fatal("LCD DMA WAIT", error);
  } else if (begun_) roundTft.endWrite();
}

void Gc9a01Display::drawModeMarker(bool whitePhosphor) {
  // The round panel has no off-image margin. Direct drawing here erases
  // live video once per second; overlays must be composed in the frame.
  (void)whitePhosphor;
}

bool Gc9a01Display::setScreenRotation(uint8_t rotation) {
  if (!begun_) return false;
  if (lcdDmaActive()) return setLcdDmaRotation(rotation) == ESP_OK;
  roundTft.setRotation(rotation & 3);
  return true;
}

void Gc9a01Display::runDiagnosticScreen() {
  if (!begun_) return;
  roundTft.setRotation(0);
  roundTft.fillScreen(0x0000);
  roundTft.fillRect(0, 0, 120, 120, 0xF800);       // red
  roundTft.fillRect(120, 0, 120, 120, 0x07E0);    // green
  roundTft.fillRect(0, 120, 120, 120, 0x001F);    // blue
  roundTft.fillRect(120, 120, 120, 120, 0xFFFF);  // white
  roundTft.drawCircle(120, 120, 116, 0xFFFF);
  roundTft.fillCircle(120, 120, 4, 0x0000);
  roundTft.setTextColor(0xFFFF);
  roundTft.setTextSize(2);
  roundTft.setCursor(95, 8);
  roundTft.print("TOP");
  roundTft.setCursor(88, 220);
  roundTft.print("BOTTOM");
  Serial.println("GC9A01_DIAG rotation=0 quadrants=R,G,B,W center=black");
}

[[noreturn]] void Gc9a01Display::fatal(const char *message,
                                       esp_err_t error) const {
  Serial.print("FATAL: ");
  Serial.print(message);
  if (error != ESP_OK) Serial.printf(" (0x%08lX)", (unsigned long)error);
  Serial.println();
  if (begun_ && !lcdDmaActive()) {
    roundTft.setRotation(0);
    roundTft.fillScreen(0x0000);
    roundTft.setTextColor(0xF800);
    roundTft.setTextSize(2);
    roundTft.setCursor(8, 10);
    roundTft.println(message);
  }
  while (true) delay(1000);
}

}  // namespace nv
