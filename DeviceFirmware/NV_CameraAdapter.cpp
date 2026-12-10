#include "NV_CameraAdapter.h"

#include <Arduino.h>

#include "NV_Config.h"
#include "esp_arduino_version.h"

namespace nv {
namespace {
#if ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 3, 11)
#define NV_HAS_CAMERA_DMA_API 1
#else
#define NV_HAS_CAMERA_DMA_API 0
#endif

CameraInitResult failure(const char *reason, esp_err_t error = ESP_FAIL) {
  return {reason, error, false};
}
}  // namespace

CameraInitResult initializeCamera() {
  camera_config_t config = {};
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer = LEDC_TIMER_0;
  config.pin_d0 = cfg::kCamD0;
  config.pin_d1 = cfg::kCamD1;
  config.pin_d2 = cfg::kCamD2;
  config.pin_d3 = cfg::kCamD3;
  config.pin_d4 = cfg::kCamD4;
  config.pin_d5 = cfg::kCamD5;
  config.pin_d6 = cfg::kCamD6;
  config.pin_d7 = cfg::kCamD7;
  config.pin_xclk = cfg::kCamXclk;
  config.pin_pclk = cfg::kCamPclk;
  config.pin_vsync = cfg::kCamVsync;
  config.pin_href = cfg::kCamHref;
  config.pin_sccb_sda = cfg::kCamSiod;
  config.pin_sccb_scl = cfg::kCamSioc;
  config.pin_pwdn = cfg::kCamPwdn;
  config.pin_reset = cfg::kCamReset;
  config.xclk_freq_hz = 12000000;
  // Keep the source YUV422 frame and read its Y bytes in the renderer.
  config.pixel_format = PIXFORMAT_YUV422;
  config.frame_size = FRAMESIZE_240X240;
  config.jpeg_quality = 12;
  config.fb_count = psramFound() ? 3 : 1;
  config.fb_location = psramFound() ? CAMERA_FB_IN_PSRAM : CAMERA_FB_IN_DRAM;
  config.grab_mode = CAMERA_GRAB_LATEST;

  esp_err_t error = esp_camera_init(&config);
  if (error != ESP_OK) return failure("CAMERA ERROR", error);

  sensor_t *sensor = esp_camera_sensor_get();
#if NV_HAS_CAMERA_DMA_API
  const bool useDMA = NV_CAMERA_PSRAM_DMA && psramFound() && sensor &&
                      (sensor->id.PID == OV3660_PID || sensor->id.PID == OV2640_PID);
  if (psramFound() && esp_camera_get_psram_mode() != useDMA) {
    error = esp_camera_set_psram_mode(useDMA);
    if (error != ESP_OK) return failure("DMA INIT ERROR", error);
    sensor = esp_camera_sensor_get();
  }
  Serial.printf("CAMERA_PSRAM_DMA=%s\n",
                esp_camera_get_psram_mode() ? "ON" : "OFF");
#else
  Serial.println("CAMERA_PSRAM_DMA=driver default (runtime API not enabled)");
#endif
  if (sensor) {
    Serial.printf("CAMERA_OK PID=0x%04X, PSRAM=%s\n",
                  sensor->id.PID, psramFound() ? "YES" : "NO");
  }
  if (sensor && sensor->id.PID == OV2640_PID) {
    constexpr int sensorCLKRC = 0x111;
    const int before = sensor->get_reg(sensor, sensorCLKRC, 0xFF);
    if (before < 0 || sensor->set_reg(sensor, sensorCLKRC, 0x3F,
                                      cfg::kOv2640ClkDiv) != 0) {
      return failure("OV2640 CLK ERROR");
    }
    const int after = sensor->get_reg(sensor, sensorCLKRC, 0xFF);
    if (sensor->set_reg(sensor, 0x0D3, 0xFF,
                        cfg::kOv2640DvpStartDiv) != 0) {
      return failure("OV2640 DVP ERROR");
    }
    Serial.printf("OV2640_CLKRC=0x%02X->0x%02X DVP=0x%02X\n", before, after,
                  sensor->get_reg(sensor, 0x0D3, 0xFF));
    if (after < 0 || (after & 0x3F) != cfg::kOv2640ClkDiv) {
      return failure("OV2640 CLK VERIFY");
    }
    if (!sensor->set_bpc || sensor->set_bpc(sensor, 1) != 0) {
      return failure("BPC ERROR");
    }
    if (!sensor->set_wpc || sensor->set_wpc(sensor, 1) != 0) {
      return failure("WPC ERROR");
    }
    Serial.println("OV2640_PIXEL_CORRECTION=BPC+WPC");
  }
  if (sensor && sensor->id.PID == OV3660_PID) {
    if (sensor->set_vflip(sensor, 1) != 0) return failure("VFLIP ERROR");
    const int pllResult = sensor->set_pll(
        sensor, false, cfg::kOv3660PllMultiplier, 1, 0, 0, 0, true, 8);
    Serial.printf("OV3660_FAST_PLL=%s\n", pllResult == 0 ? "OK" : "FAILED");
  }
  return {nullptr, ESP_OK, true};
}

}  // namespace nv
