#include "domains/media/libs/audio/dsp/noise.h"

#include <cmath>

namespace audio {

float Random::Share() {
  // SplitMix32.
  std::uint32_t mixed = state_ += 0x9e3779b9u;
  mixed = (mixed ^ (mixed >> 16)) * 0x21f0aaadu;
  mixed = (mixed ^ (mixed >> 15)) * 0x735a2d97u;
  mixed ^= mixed >> 15;
  return static_cast<float>(mixed >> 8) / static_cast<float>(1u << 24);
}

float Random::Signed() { return 2.0f * Share() - 1.0f; }

float White(Random& random, float sample_rate) {
  // The same loudness spreads over more pitches at a higher rate.
  constexpr float kUsual = 48000.0f;
  return std::sqrt(sample_rate / kUsual) * random.Signed();
}

}  // namespace audio
