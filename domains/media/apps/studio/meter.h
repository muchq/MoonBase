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
    const float loud = juce::Decibels::gainToDecibels(peak, kQuietest);
    top_ = std::max(top_, std::min(loud, kTop));
    const float now = std::min(loud, kLoudest);
    decibels_ = std::max(now, last - kFall);
    return decibels_ != last;
  }
  float decibels() const { return decibels_; }
  // The loudest so far, which may be over what the meter shows, and from now on.
  float top() const { return top_; }
  void Forget() { top_ = kQuietest; }

 private:
  static constexpr float kFall = 1.8f;  // In a frame.

  static constexpr float kTop = 99.9f;

  float decibels_ = kQuietest, top_ = kQuietest;
};

}  // namespace studio

#endif
