#include "domains/media/libs/audio/dsp/filter.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace audio {
namespace {

// The filter's damping: 2 is no peak, 0 would ring forever.
float Damping(float resonance) { return 2.0f - 1.9f * std::clamp(resonance, 0.0f, 1.0f); }

}  // namespace

void LowPass::Reset() { band_ = low_ = 0.0f; }

float LowPass::Process(float in, float cutoff_hz, float resonance, float sample_rate) {
  const float g =
      std::tan(std::numbers::pi_v<float> * std::clamp(cutoff_hz / sample_rate, 0.0001f, 0.45f));
  const float k = Damping(resonance);
  const float high = (in - (g + k) * band_ - low_) / (1.0f + g * (g + k));
  const float band = g * high + band_;
  const float low = g * band + low_;
  band_ = g * high + band;
  low_ = g * band + low;
  return low;
}

float LowPass::Magnitude(float hz, float cutoff_hz, float resonance) {
  const float ratio = hz / cutoff_hz;
  return 1.0f / std::hypot(1.0f - ratio * ratio, Damping(resonance) * ratio);
}

}  // namespace audio
