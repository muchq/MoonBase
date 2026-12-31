#ifndef DOMAINS_MEDIA_APPS_STUDIO_METER_H
#define DOMAINS_MEDIA_APPS_STUDIO_METER_H

#include <juce_audio_basics/juce_audio_basics.h>

#include <algorithm>
#include <utility>

namespace studio {

// How loud something is, to show: up at once, and down slowly enough to be seen.
class Meter {
 public:
  static constexpr float kQuietest = -60.0f;  // Decibels, at its foot.

  // The loudest sample since the last frame. Whether there is something else to show.
  bool Take(float peak) {
    const float now = std::max(juce::Decibels::gainToDecibels(peak, kQuietest), decibels_ - kFall);
    return std::exchange(decibels_, std::max(now, kQuietest)) != decibels_;
  }
  float decibels() const { return decibels_; }

 private:
  static constexpr float kFall = 1.8f;  // In a frame.

  float decibels_ = kQuietest;
};

}  // namespace studio

#endif
