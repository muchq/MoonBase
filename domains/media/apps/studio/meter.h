#ifndef DOMAINS_MEDIA_APPS_STUDIO_METER_H
#define DOMAINS_MEDIA_APPS_STUDIO_METER_H

#include <juce_audio_basics/juce_audio_basics.h>

#include <algorithm>

namespace studio {

// How loud something is, to show: up at once, and down slowly enough to be seen.
class Meter {
 public:
  static constexpr float kQuietest = -60.0f;  // Decibels, at its foot.
  static constexpr float kLoudest = 12.0f;    // It falls from there whatever a plug-in made.

  // The loudest sample since the last frame. Whether there is something else to show.
  bool Take(float peak) {
    const float last = decibels_;
    const float now = std::min(juce::Decibels::gainToDecibels(peak, kQuietest), kLoudest);
    decibels_ = std::max(now, last - kFall);
    return decibels_ != last;
  }
  float decibels() const { return decibels_; }

 private:
  static constexpr float kFall = 1.8f;  // In a frame.

  float decibels_ = kQuietest;
};

}  // namespace studio

#endif
