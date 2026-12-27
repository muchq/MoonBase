#include "domains/media/libs/audio/dsp/drive.h"

#include <cmath>
#include <numbers>

namespace audio {

float Drive::Next(float in, float gain, float sample_rate) {
  constexpr float kSlowestHz = 5.0f;  // Below any note, so only the offset goes.
  const float driven = std::tanh(gain * in);
  const float added = driven - std::tanh(in);
  lean_ += 2.0f * std::numbers::pi_v<float> * kSlowestHz / sample_rate * (added - lean_);
  // The most it can reach once shifted, so that it stays in range.
  return (driven - lean_) / (1.0f + std::abs(lean_));
}

}  // namespace audio
