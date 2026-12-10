#include "NV_VideoCore.h"

#include <limits.h>

namespace nv {
namespace {
constexpr uint8_t kBayer4x4[16] = {
    0, 8, 2, 10, 12, 4, 14, 6,
    3, 11, 1, 9, 15, 7, 13, 5};

uint16_t rgb444(bool whitePhosphor, uint8_t value) {
  const uint8_t r = whitePhosphor ? (value * 235U + 127U) / 255U : 0;
  const uint8_t g = whitePhosphor ? (value * 250U + 127U) / 255U : value;
  const uint8_t b = whitePhosphor ? value : 0;
  return static_cast<uint16_t>(((r >> 4) << 8) | ((g >> 4) << 4) | (b >> 4));
}
}  // namespace

void buildColorTables(bool whitePhosphor, uint16_t color444[256],
                      uint16_t dither444[256][16]) {
  if (!color444 || !dither444) return;
  for (unsigned gray = 0; gray < 256; ++gray) {
    color444[gray] = rgb444(whitePhosphor, static_cast<uint8_t>(gray));
  }
  for (unsigned phase = 0; phase < 16; ++phase) {
    for (unsigned gray = 0; gray < 256; ++gray) {
      unsigned level = gray >> 4;
      if (level < 15 && (gray & 0x0fU) > kBayer4x4[phase]) ++level;
      dither444[gray][phase] =
          rgb444(whitePhosphor, static_cast<uint8_t>(level * 17));
    }
  }
}

void buildCircularMask(int imageSize, uint8_t *left, uint8_t *right) {
  if (imageSize <= 0 || imageSize > UINT8_MAX || !left || !right) return;
  const int diameterMinusOne = imageSize - 1;
  const int radiusSquared = diameterMinusOne * diameterMinusOne;
  for (int y = 0; y < imageSize; ++y) {
    int rowLeft = imageSize;
    int rowRight = -1;
    const int dy = 2 * y - diameterMinusOne;
    for (int x = 0; x < imageSize; ++x) {
      const int dx = 2 * x - diameterMinusOne;
      if (dx * dx + dy * dy <= radiusSquared) {
        if (rowLeft == imageSize) rowLeft = x;
        rowRight = x;
      }
    }
    left[y] = static_cast<uint8_t>(rowLeft);
    right[y] = static_cast<uint8_t>(rowRight < 0 ? 0 : rowRight);
  }
}

uint32_t buildTransferPlan(int imageSize, int blockLines,
                           const uint8_t *circleLeft,
                           const uint8_t *circleRight,
                           TransferBlock *blocks, size_t blockCapacity) {
  if (imageSize <= 0 || imageSize > UINT8_MAX || blockLines <= 0 ||
      !circleLeft || !circleRight || !blocks) return 0;
  const size_t blockCount =
      static_cast<size_t>((imageSize + blockLines - 1) / blockLines);
  if (blockCapacity < blockCount) return 0;
  uint32_t pixels = 0;
  for (size_t b = 0; b < blockCount; ++b) {
    const int y0 = static_cast<int>(b) * blockLines;
    const int lines = (y0 + blockLines <= imageSize)
        ? blockLines : imageSize - y0;
    int left = imageSize;
    int right = -1;
    for (int y = y0; y < y0 + lines; ++y) {
      if (circleLeft[y] <= circleRight[y]) {
        if (circleLeft[y] < left) left = circleLeft[y];
        if (circleRight[y] > right) right = circleRight[y];
      }
    }
    blocks[b].left = static_cast<uint8_t>(right >= left ? left : 0);
    blocks[b].width = static_cast<uint8_t>(right >= left ? right - left + 1 : 0);
    pixels += static_cast<uint32_t>(blocks[b].width) * lines;
  }
  return pixels;
}

size_t packRgb444(const uint16_t *pixels, size_t count,
                  uint8_t *destination, size_t capacity) {
  if (count == 0) return 0;
  if (!pixels || !destination || count > (SIZE_MAX - 1) / 3) return 0;
  const size_t required = (count * 3 + 1) / 2;
  if (capacity < required) return 0;
  size_t input = 0;
  size_t output = 0;
  while (input + 1 < count) {
    const uint16_t first = pixels[input++];
    const uint16_t second = pixels[input++];
    destination[output++] = static_cast<uint8_t>(first >> 4);
    destination[output++] = static_cast<uint8_t>((first << 4) | (second >> 8));
    destination[output++] = static_cast<uint8_t>(second);
  }
  if (input < count) {
    const uint16_t last = pixels[input];
    destination[output++] = static_cast<uint8_t>(last >> 4);
    destination[output++] = static_cast<uint8_t>(last << 4);
  }
  return output;
}

}  // namespace nv
