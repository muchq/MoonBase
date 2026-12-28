#include "domains/media/libs/audio/dsp/filter.h"

#include <algorithm>
#include <cmath>

namespace audio {
namespace {

// A stage's damping: 2 is no peak, 0 would ring forever.
float Damping(float resonance) { return 2.0f - 1.9f * std::clamp(resonance, 0.0f, 1.0f); }

// The damping of every stage after the first. At 1, a stage leaves the cutoff
// as loud as it was, so the peak is the first stage's at any slope. A notch has
// no peak, and all its stages narrow together.
float LaterDamping(FilterType type, float first) {
  return type == FilterType::kNotch ? first : 1.0f;
}

// How much of a stage's low, band and high outputs make each type.
std::array<float, 3> Mix(FilterType type) {
  switch (type) {
    case FilterType::kLowPass:
      return {1.0f, 0.0f, 0.0f};
    case FilterType::kHighPass:
      return {0.0f, 0.0f, 1.0f};
    case FilterType::kBandPass:
      return {0.0f, 1.0f, 0.0f};
    case FilterType::kNotch:
      return {1.0f, 0.0f, 1.0f};
  }
  return {};
}

}  // namespace

void Filter::Reset() {
  stages_ = {};
  snap_ = true;
}

float Filter::Process(float in, const FilterSettings& settings, float sample_rate,
                      float smoothing) {
  const float pitch = Poles::Pitch(settings.cutoff_hz, sample_rate);
  const float first = Damping(settings.resonance);
  const float coefficient = snap_ ? 1.0f : smoothing;
  snap_ = false;
  const float later = later_damping_.Next(LaterDamping(settings.type, first), coefficient);
  std::array<float, 3> mix = Mix(settings.type);
  for (size_t i = 0; i < mix.size(); ++i) mix[i] = mix_[i].Next(mix[i], coefficient);

  // Every stage always runs, so a change of slope is only a fade between them.
  float signal = in;
  float out = 0.0f;
  for (size_t i = 0; i < stages_.size(); ++i) {
    const auto [low, band, high] = stages_[i].Next(signal, pitch, i == 0 ? first : later);
    signal = mix[0] * low + mix[1] * band + mix[2] * high;
    const float heard = i + 1 == Stages(settings.slope) ? 1.0f : 0.0f;
    out += taps_[i].Next(heard, coefficient) * signal;
  }
  return out;
}

float Filter::Magnitude(float hz, const FilterSettings& settings) {
  const float ratio = hz / settings.cutoff_hz;
  const float square = ratio * ratio;
  const auto mix = Mix(settings.type);
  const float passed = std::hypot(mix[0] - mix[2] * square, mix[1] * ratio);
  const auto stage = [&](float k) { return passed / std::hypot(1.0f - square, k * ratio); };
  const float first = Damping(settings.resonance);
  return stage(first) * std::pow(stage(LaterDamping(settings.type, first)),
                                 static_cast<float>(Stages(settings.slope) - 1));
}

}  // namespace audio
