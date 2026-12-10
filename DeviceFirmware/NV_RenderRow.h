#pragma once
#include <stdint.h>

namespace nv {
// Each input sample is read once. Neighbors remain unfiltered, matching the
// original isolated-outlier filter exactly (including both circle edges).
inline void renderRow(const uint8_t* source, int stride, int count, int x, int y,
                      const uint16_t* plain, const uint16_t (*dither)[16],
                      bool filter, bool ordered, uint16_t* out) {
  if (count <= 0) return;
  uint8_t current = *source;
  uint8_t previous = current;
  const unsigned rowPhase = (y & 3) << 2;
  for (int i = 0; i < count; ++i) {
    const uint8_t next = i + 1 < count ? source[stride] : current;
    uint8_t gray = current;
    if (filter) {
      const int lo = previous < next ? previous : next;
      const int hi = previous > next ? previous : next;
      if (hi - lo <= 20) {
        if (lo - gray >= 12) gray = static_cast<uint8_t>(lo);
        else if (gray - hi >= 12) gray = static_cast<uint8_t>(hi);
      }
    }
    out[i] = ordered ? dither[gray][rowPhase | ((x + i) & 3)] : plain[gray];
    previous = current;
    current = next;
    source += stride;
  }
}
}  // namespace nv
