#include "NV_FrameStats.h"

#include <math.h>

namespace nv {

void FrameIntervalStats::reset() {
  count_ = 0;
  overflow_ = false;
}

void FrameIntervalStats::record(uint64_t intervalUs) {
  if (intervalUs > UINT32_MAX) intervalUs = UINT32_MAX;
  if (count_ < kFrameIntervalCapacity) {
    intervals_[count_++] = static_cast<uint32_t>(intervalUs);
  } else {
    overflow_ = true;
  }
}

FrameIntervalSummary FrameIntervalStats::summarize() const {
  FrameIntervalSummary result{};
  result.samples = count_;
  result.overflow = overflow_;
  if (count_ == 0 || overflow_) return result;

  uint32_t sorted[kFrameIntervalCapacity];
  double mean = 0.0;
  double sumSquaredDelta = 0.0;
  for (size_t i = 0; i < count_; ++i) {
    sorted[i] = intervals_[i];
    const double delta = static_cast<double>(intervals_[i]) - mean;
    mean += delta / static_cast<double>(i + 1);
    sumSquaredDelta += delta * (static_cast<double>(intervals_[i]) - mean);
  }
  for (size_t i = 1; i < count_; ++i) {
    const uint32_t value = sorted[i];
    size_t j = i;
    while (j > 0 && sorted[j - 1] > value) {
      sorted[j] = sorted[j - 1];
      --j;
    }
    sorted[j] = value;
  }
  const size_t p95Index = (95 * count_ + 99) / 100 - 1;
  const size_t p99Index = (99 * count_ + 99) / 100 - 1;
  result.meanUs = mean;
  result.p95Us = sorted[p95Index];
  result.p99Us = sorted[p99Index];
  result.maxUs = sorted[count_ - 1];
  result.jitterStdDevUs = sqrt(sumSquaredDelta / static_cast<double>(count_));
  return result;
}

}  // namespace nv
