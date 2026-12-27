#include "domains/media/libs/audio/dsp/lfo.h"

#include <algorithm>
#include <cmath>

#include "domains/media/libs/audio/dsp/oscillator.h"

namespace audio {
namespace {

// The LFO, between -1 and 1. The triangle starts from 0, going up.
float Swing(LfoShape shape, float phase, float held) {
  switch (shape) {
    case LfoShape::kTriangle:
      return WaveShape(Wave::kTriangle, phase < 0.75f ? phase + 0.25f : phase - 0.75f, 0.5f);
    case LfoShape::kSquare:
      return WaveShape(Wave::kPulse, phase, 0.5f);
    case LfoShape::kSawUp:
      return WaveShape(Wave::kSaw, phase, 0.5f);
    case LfoShape::kSawDown:
      return -WaveShape(Wave::kSaw, phase, 0.5f);
    case LfoShape::kRandom:
      return held;
  }
  return 0.0f;
}

}  // namespace

float Lfo::Draw() {
  constexpr auto kMost = static_cast<float>(std::minstd_rand::max());
  return 2.0f * static_cast<float>(random_()) / kMost - 1.0f;
}

float Lfo::Next(LfoShape shape, float hz, float sample_rate, float smoothing) {
  phase_ += static_cast<double>(hz) / static_cast<double>(sample_rate);
  if (phase_ >= 1.0) {
    phase_ -= 1.0;
    held_ = Draw();
  }
  const float level = Swing(shape, phase(), held_);
  // No slope moves this far in a sample, so it is a jump. The rest is untouched.
  constexpr float kJump = 0.02f;
  if (std::abs(level - last_) > kJump) behind_ += last_ - level;
  last_ = level;
  behind_ -= smoothing * behind_;
  return std::clamp(level + behind_, -1.0f, 1.0f);
}

}  // namespace audio
