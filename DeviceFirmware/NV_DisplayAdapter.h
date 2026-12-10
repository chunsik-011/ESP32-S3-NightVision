#pragma once

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

namespace nv {

class DisplayAdapter {
 public:
  virtual ~DisplayAdapter() = default;
  virtual bool begin(bool whitePhosphor) = 0;
  virtual bool initializeFpsOverlay() = 0;
  virtual void updateFpsOverlay(float fps) = 0;
  virtual bool fpsGlyphPixel(int x, int y) const = 0;
  virtual void setRgb444Input() = 0;
  virtual void startFrame() = 0;
  virtual bool writePackedRgb444(int x, int y, int width, int height,
                                 const uint8_t *bytes, size_t byteCount) = 0;
  virtual void endFrame() = 0;
  virtual void drawModeMarker(bool whitePhosphor) = 0;
  [[noreturn]] virtual void fatal(const char *message,
                                  esp_err_t error = ESP_OK) const = 0;
};

class St7789Display final : public DisplayAdapter {
 public:
  bool begin(bool whitePhosphor) override;
  bool initializeFpsOverlay() override;
  void updateFpsOverlay(float fps) override;
  bool fpsGlyphPixel(int x, int y) const override;
  void setRgb444Input() override;
  void startFrame() override;
  bool writePackedRgb444(int x, int y, int width, int height,
                         const uint8_t *bytes, size_t byteCount) override;
  void endFrame() override;
  void drawModeMarker(bool whitePhosphor) override;
  [[noreturn]] void fatal(const char *message,
                          esp_err_t error = ESP_OK) const override;

 private:
  bool begun_ = false;
};

// GC9A01 uses the library-supported RGB565 serial pixel format. Incoming
// packed RGB444 blocks are expanded to RGB565 in a fixed-size line buffer.
class Gc9a01Display final : public DisplayAdapter {
 public:
  bool begin(bool whitePhosphor) override;
  bool initializeFpsOverlay() override;
  void updateFpsOverlay(float fps) override;
  bool fpsGlyphPixel(int x, int y) const override;
  void setRgb444Input() override;
  void startFrame() override;
  bool writePackedRgb444(int x, int y, int width, int height,
                         const uint8_t *bytes, size_t byteCount) override;
  void endFrame() override;
  void drawModeMarker(bool whitePhosphor) override;
  bool writeWireRgb565(int x, int y, int width, int height, uint16_t *pixels, size_t count);
  bool setScreenRotation(uint8_t rotation);
  void runDiagnosticScreen();
  [[noreturn]] void fatal(const char *message,
                          esp_err_t error = ESP_OK) const override;

 private:
  bool begun_ = false;
};

}  // namespace nv
