#pragma once
#include <stdint.h>
namespace nv {
// Preserve exactly the previous 4-bit palette expansion; ESP32 is little-endian.
constexpr uint16_t rgb444ToWire565(uint16_t c) {
  const uint16_t r = (c >> 8) & 15;
  const uint16_t g = (c >> 4) & 15;
  const uint16_t b = c & 15;
  const uint16_t v = ((r * 31 / 15) << 11) | ((g * 63 / 15) << 5) | (b * 31 / 15);
  return static_cast<uint16_t>((v << 8) | (v >> 8));
}
}
