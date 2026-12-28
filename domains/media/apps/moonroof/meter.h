#ifndef DOMAINS_MEDIA_APPS_MOONROOF_METER_H
#define DOMAINS_MEDIA_APPS_MOONROOF_METER_H

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace moonroof {

// The last few seconds of what the limiter did, passed from the audio thread to the
// editor without a lock.
class Meter {
 public:
  // The extremes of one moment.
  struct Moment {
    float level = 0.0f;  // The most of the output.
    float gain = 1.0f;   // The least of the limiter's.
    bool operator==(const Moment&) const = default;
  };
  static constexpr size_t kShown = 240;
  static constexpr float kMoment = 1.0f / 60.0f;  // Seconds.
  using Moments = std::array<Moment, kShown>;

  // These are for the audio thread, or while there isn't one.
  void Prepare(float sample_rate);
  void Add(const Moment& frame);

  // The oldest first. For any thread.
  Moments Read() const;

 private:
  struct Slot {
    std::atomic<float> level{0.0f};
    std::atomic<float> gain{1.0f};
  };
  // More than are shown, so that the next ones don't land in those being read.
  static constexpr size_t kSlots = 256;

  std::array<Slot, kSlots> slots_;
  std::atomic<std::uint32_t> count_{0};  // Wraps round, evenly.
  static_assert((std::uint64_t{1} << 32) % kSlots == 0);

  int length_ = 800;  // Of a moment, in frames.
  int frames_ = 0;
  Moment now_;
};

}  // namespace moonroof

#endif
