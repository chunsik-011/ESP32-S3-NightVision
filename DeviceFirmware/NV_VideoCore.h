#pragma once

#include <stddef.h>
#include <stdint.h>

namespace nv {

struct TransferBlock {
  uint8_t left;
  uint8_t width;
};

// The palette values are packed 12-bit RGB444 values in uint16_t containers.
void buildColorTables(bool whitePhosphor, uint16_t color444[256],
                      uint16_t dither444[256][16]);
void buildCircularMask(int imageSize, uint8_t *left, uint8_t *right);
uint32_t buildTransferPlan(int imageSize, int blockLines,
                           const uint8_t *circleLeft,
                           const uint8_t *circleRight,
                           TransferBlock *blocks, size_t blockCapacity);

// Packs continuous RGB444 pixels MSB-first. For an odd count, the low nibble
// of the final byte is zero. Returns bytes written, or 0 on invalid input.
size_t packRgb444(const uint16_t *pixels, size_t count,
                  uint8_t *destination, size_t capacity);

}  // namespace nv
