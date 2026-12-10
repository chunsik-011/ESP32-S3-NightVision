#pragma once

#include <stdint.h>

// Hardware and image settings retained from the SHA-256 identified sketch.
// NV_DISPLAY_TARGET: 0 = ST7789 landscape, 1 = GC9A01 round panel.
#ifndef NV_DISPLAY_TARGET
#define NV_DISPLAY_TARGET 1
#endif

#ifndef NV_WHITE_PHOSPHOR
#define NV_WHITE_PHOSPHOR 1
#endif
#ifndef NV_CAMERA_PSRAM_DMA
#define NV_CAMERA_PSRAM_DMA 1
#endif
#ifndef NV_VERTICAL_LINE_FILTER
#define NV_VERTICAL_LINE_FILTER 1
#endif
#ifndef NV_RGB444_ORDERED_DITHER
#define NV_RGB444_ORDERED_DITHER 1
#endif
#ifndef NV_DISPLAY_DIAGNOSTIC_ONLY
#define NV_DISPLAY_DIAGNOSTIC_ONLY 0
#endif

#ifndef NV_LCD_DMA
#define NV_LCD_DMA 1
#endif

namespace nv::cfg {
constexpr int kModeButtonGpio = 0;

constexpr int kLcdCs = 42;
constexpr int kLcdDc = 40;
constexpr int kLcdRst = 41;
constexpr int kLcdMosi = 39;
constexpr int kLcdSclk = 38;

constexpr int kCamPwdn = -1;
constexpr int kCamReset = -1;
constexpr int kCamXclk = 15;
constexpr int kCamSiod = 4;
constexpr int kCamSioc = 5;
constexpr int kCamD0 = 11;
constexpr int kCamD1 = 9;
constexpr int kCamD2 = 8;
constexpr int kCamD3 = 10;
constexpr int kCamD4 = 12;
constexpr int kCamD5 = 18;
constexpr int kCamD6 = 17;
constexpr int kCamD7 = 16;
constexpr int kCamVsync = 6;
constexpr int kCamHref = 7;
constexpr int kCamPclk = 13;

#if NV_DISPLAY_TARGET == 1
constexpr int kTftNativeWidth = 240;
constexpr int kTftNativeHeight = 240;
constexpr int kDisplayWidth = 240;
constexpr int kDisplayHeight = 240;
constexpr int kImageShiftX = 0;
constexpr int kImageRotation = 3;  // Housing: rotate content counterclockwise, FPS from 9 to 6 oclock.
#else
constexpr int kTftNativeWidth = 240;
constexpr int kTftNativeHeight = 320;
constexpr int kDisplayWidth = 320;
constexpr int kDisplayHeight = 240;
constexpr int kImageShiftX = 20;
constexpr int kImageRotation = 3;
#endif
constexpr int kImageSize = 240;
constexpr int kImageX = (kDisplayWidth - kImageSize) / 2 + kImageShiftX;
constexpr int kBlockLines = 8;
constexpr int kBlockCount = (kImageSize + kBlockLines - 1) / kBlockLines;
constexpr uint32_t kLcdSpiHz = 75000000;
constexpr uint32_t kGc9a01SpiHz = 80000000;  // APB clock; validate signal integrity on actual wiring
constexpr int kOv2640ClkDiv = 0;
constexpr int kOv2640DvpStartDiv = 4;
constexpr int kOv3660PllMultiplier = 16;

constexpr int kFpsLabelTextWidth = 36;
constexpr int kFpsLabelBoxWidth = kFpsLabelTextWidth + 4;
constexpr int kFpsLabelBoxHeight = 20;
constexpr int kFpsLabelX = kImageX + (kImageSize - kFpsLabelTextWidth) / 2;
constexpr int kFpsLabelY = kDisplayHeight - 28;
constexpr int kFpsLabelLocalX = kFpsLabelX - 2 - kImageX;
constexpr int kFpsLabelLocalY = kFpsLabelY - 1;

constexpr int kMaxRgb444PixelsPerBlock = kImageSize * kBlockLines;
constexpr int kRgb444BufferBytes = (kMaxRgb444PixelsPerBlock * 3 + 1) / 2;
}  // namespace nv::cfg


