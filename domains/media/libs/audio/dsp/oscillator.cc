#include "domains/media/libs/audio/dsp/oscillator.h"

#include <cmath>
#include <numbers>
#include <utility>

namespace audio {

float WaveShape(Wave wave, double phase, float width) {
  const auto rounded = static_cast<float>(phase);
  switch (wave) {
    case Wave::kSaw:
      return 2.0f * rounded - 1.0f;
    case Wave::kPulse:  // Rounding could take the phase over the width.
      return phase < static_cast<double>(width) ? 1.0f : -1.0f;
    case Wave::kTriangle:
      return 1.0f - 4.0f * std::abs(rounded - 0.5f);
    case Wave::kSine:
      return std::sin(2.0f * std::numbers::pi_v<float> * rounded);
  }
  return 0.0f;
}

void Oscillator::Reset(double phase) {
  *this = {};
  phase_ = phase;
}

void Oscillator::Step(float height, float ago) {
  // PolyBLEP: the difference between a hard step and a band-limited one, on the
  // samples either side of it.
  held_ += height / 2.0f * ago * ago;
  correction_ -= height / 2.0f * (1.0f - ago) * (1.0f - ago);
}

float Oscillator::Next(Wave wave, float increment, float width) {
  correction_ = 0.0f;
  const double end = phase_ + static_cast<double>(increment);
  if (wave == Wave::kPulse) {
    // The pulse is high while the phase is behind the width. Both move, so
    // either can overtake the other, anywhere between two samples.
    const auto before = static_cast<float>(phase_ - static_cast<double>(width_));
    const auto after = static_cast<float>(end - static_cast<double>(width));
    if ((before < 0.0f) != (after < 0.0f))
      Step(before < 0.0f ? -2.0f : 2.0f, after / (after - before));
  }
  phase_ = end;
  width_ = width;
  if (end >= 1.0) {
    phase_ -= 1.0;
    const float ago = static_cast<float>(phase_) / increment;
    if (wave == Wave::kSaw) Step(-2.0f, ago);
    if (wave == Wave::kPulse) Step(2.0f, ago);
  }
  // A pulse that isn't even has an average. Taking it off keeps notes from
  // thumping.
  const float average = wave == Wave::kPulse ? 2.0f * width - 1.0f : 0.0f;
  return std::exchange(held_, WaveShape(wave, phase_, width) - average + correction_);
}

}  // namespace audio
