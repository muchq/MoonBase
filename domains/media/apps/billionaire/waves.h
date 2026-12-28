#ifndef DOMAINS_MEDIA_APPS_BILLIONAIRE_WAVES_H
#define DOMAINS_MEDIA_APPS_BILLIONAIRE_WAVES_H

#include <algorithm>
#include <array>

#include "domains/media/apps/billionaire/patch.h"

namespace billionaire {

// Every wave but the sine, worked out once with fewer and fewer partials.
class Waves {
 public:
  // The most partials there are, for the lowest notes.
  static constexpr int kMost = 256;

  // The first call takes a few milliseconds, so not on the audio thread.
  static const Waves& Get();

  // A wave with none but its first `partials`, from 1, where any is a sine. More come
  // in smoothly.
  struct Part {
    // At any place, in cycles.
    float At(double cycles) const;
    const float* fewer;
    const float* more;
    float mix;
    float steepest;  // How many times as steep as a sine it gets.
  };
  Part With(Wave wave, float partials) const;
  // How many of those there can be.
  static float Most(float partials) {
    return std::clamp(partials, 1.0f, static_cast<float>(kMost));
  }

 private:
  static constexpr int kLength = 4096;
  struct Table {
    std::array<float, kLength + 1> samples;  // The first is last too.
    float steepest;
  };

  Waves();

  // For each, twice as many partials as the one before, from 1.
  std::array<std::array<Table, 9>, kWaves.size()> tables_;
};

}  // namespace billionaire

#endif
