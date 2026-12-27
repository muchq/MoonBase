#ifndef DOMAINS_MEDIA_LIBS_AUDIO_TESTING_SIGNAL_H
#define DOMAINS_MEDIA_LIBS_AUDIO_TESTING_SIGNAL_H

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

// What tests ask about a sound.
namespace audio::testing {

inline float Peak(const std::vector<float>& samples) {
  float peak = 0;
  for (float s : samples) peak = std::max(peak, std::abs(s));
  return peak;
}

inline float LargestStep(const std::vector<float>& samples) {
  float step = 0;
  for (size_t i = 1; i < samples.size(); ++i)
    step = std::max(step, std::abs(samples[i] - samples[i - 1]));
  return step;
}

// Amplitude of the component at `hz`, through a Hann window.
inline float Tone(const std::vector<float>& samples, float hz, float sample_rate) {
  double re = 0, im = 0, total = 0;
  for (size_t i = 0; i < samples.size(); ++i) {
    const double t = static_cast<double>(i);
    const double window =
        0.5 - 0.5 * std::cos(2 * std::numbers::pi * t / static_cast<double>(samples.size()));
    const double angle = 2 * std::numbers::pi * hz * t / sample_rate;
    re += window * samples[i] * std::cos(angle);
    im += window * samples[i] * std::sin(angle);
    total += window;
  }
  return static_cast<float>(2 * std::hypot(re, im) / total);
}

}  // namespace audio::testing

#endif
