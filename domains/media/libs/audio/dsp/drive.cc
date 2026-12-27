#include "domains/media/libs/audio/dsp/drive.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace audio {
namespace {

// How much of the added offset to take up in each sample.
float Leaning(float sample_rate) {
  constexpr float kSlowestHz = 5.0f;  // Below all but the lowest notes.
  return 2.0f * std::numbers::pi_v<float> * kSlowestHz / sample_rate;
}

}  // namespace

float Drive::Next(float in, float gain, float sample_rate) {
  const float driven = std::tanh(gain * in);
  const float added = driven - std::tanh(in);
  lean_ += Leaning(sample_rate) * (added - lean_);
  // The most it can reach once shifted, so that it stays in range.
  return (driven - lean_) / (1.0f + std::abs(lean_));
}

std::array<float, 2> DrivePair::Next(std::array<float, 2> in, float together, float gain,
                                     float sample_rate) {
  // How large two are, by the power of both sides together.
  const auto size = [&](const std::array<float, 2>& pair) {
    const auto [a, b] = pair;
    return std::sqrt(std::max(a * a + b * b + 2.0f * together * a * b, 0.0f));
  };
  const float before = size(in);
  const bool silent = before < 1e-6f;
  const float driven = silent ? gain : std::tanh(gain * before) / before;
  const float added = driven - (silent ? 1.0f : std::tanh(before) / before);
  for (size_t i = 0; i < in.size(); ++i)
    leans_[i] += Leaning(sample_rate) * (added * in[i] - leans_[i]);
  const float room = 1.0f + size(leans_);
  return {(driven * in[0] - leans_[0]) / room, (driven * in[1] - leans_[1]) / room};
}

}  // namespace audio
