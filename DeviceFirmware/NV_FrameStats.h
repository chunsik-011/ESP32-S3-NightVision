#pragma once

#include <stddef.h>
#include <stdint.h>

namespace nv {

constexpr size_t kFrameIntervalCapacity = 128;

struct FrameIntervalSummary {
  size_t samples;
  bool overflow;
  double meanUs;
  double p95Us;
  double p99Us;
  uint32_t maxUs;
  double jitterStdDevUs;
};

class FrameIntervalStats {
 public:
  void reset();
  void record(uint64_t intervalUs);
  FrameIntervalSummary summarize() const;

 private:
  uint32_t intervals_[kFrameIntervalCapacity] = {};
  size_t count_ = 0;
  bool overflow_ = false;
};

}  // namespace nv
