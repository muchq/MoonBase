#ifndef DOMAINS_MEDIA_LIBS_ENGINE_MIX_H
#define DOMAINS_MEDIA_LIBS_ENGINE_MIX_H

#include <algorithm>
#include <array>
#include <cmath>

namespace engine {

// How a track goes into the mix, or how all of that is heard.
struct Mix {
  static constexpr double kQuietest = -60.0, kLoudest = 6.0;

  double volume = 0.0;  // In decibels, from kQuietest, which is silence, to kLoudest.
  double pan = 0.0;     // From -1, the left, to 1.
  bool mute = false;

  bool operator==(const Mix&) const = default;

  // What the left and the right are multiplied by. In the middle, both are left alone, and to a
  // side the other gets quieter, so that nothing gets louder and stereo stays that.
  std::array<float, 2> Gains() const {
    if (mute || volume <= kQuietest) return {};
    const double gain = std::pow(10.0, volume / 20.0);
    return {static_cast<float>(gain * std::min(1.0, 1.0 - pan)),
            static_cast<float>(gain * std::min(1.0, 1.0 + pan))};
  }
};

}  // namespace engine

#endif
