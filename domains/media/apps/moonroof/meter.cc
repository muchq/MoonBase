#include "domains/media/apps/moonroof/meter.h"

#include <cmath>

namespace moonroof {

void Meter::Prepare(float sample_rate) {
  length_ = std::max(1, static_cast<int>(std::lround(kMoment * sample_rate)));
  frames_ = 0;
  now_ = {};
}

void Meter::Add(const Moment& frame) {
  now_.level = std::max(now_.level, frame.level);
  now_.reduction_db = std::max(now_.reduction_db, frame.reduction_db);
  if (++frames_ < length_) return;
  const auto count = count_.load(std::memory_order_relaxed);
  auto& slot = slots_[count % kSlots];
  slot.level.store(now_.level, std::memory_order_relaxed);
  slot.reduction_db.store(now_.reduction_db, std::memory_order_relaxed);
  count_.store(count + 1, std::memory_order_release);
  frames_ = 0;
  now_ = {};
}

Meter::Moments Meter::Read() const {
  Moments moments;
  auto at = count_.load(std::memory_order_acquire) - static_cast<std::uint32_t>(kShown);
  for (auto& moment : moments) {
    const auto& slot = slots_[at++ % kSlots];
    moment = {slot.level.load(std::memory_order_relaxed),
              slot.reduction_db.load(std::memory_order_relaxed)};
  }
  return moments;
}

}  // namespace moonroof
