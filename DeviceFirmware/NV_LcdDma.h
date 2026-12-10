#pragma once
#include <stdint.h>
#include <stddef.h>
#include "esp_err.h"
namespace nv {
esp_err_t beginLcdDma();
esp_err_t finishLcdDma();
esp_err_t queueLcdDma(int x, int y, int width, int height,
                      const uint16_t *pixels, size_t count);
bool lcdDmaActive();
esp_err_t setLcdDmaRotation(uint8_t rotation);
}
