#include "domains/media/apps/multienvelope/lfo.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace multienvelope {
namespace {

using audio::LfoShape;

// The ones audio::Lfo has, under its names for them.
constexpr LfoShape Shared(Wave wave) {
  switch (wave) {
    case Wave::kSquare:
      return LfoShape::kSquare;
    case Wave::kSawUp:
      return LfoShape::kSawUp;
    case Wave::kSawDown:
      return LfoShape::kSawDown;
    case Wave::kRandom:
      return LfoShape::kRandom;
    case Wave::kSmooth:
      return LfoShape::kSmooth;
    case Wave::kPerlin:
      return LfoShape::kPerlin;
    case Wave::kWalk:
      return LfoShape::kWalk;
    case Wave::kCoin:
      return LfoShape::kCoin;
    default:
      return LfoShape::kTriangle;
  }
}

}  // namespace

bool Repeats(Wave wave) {
  return wave <= Wave::kSawDown || wave == Wave::kCustom;
}

void Lfo::Restart() {
  lfo_.Restart();
  chaos_.Reset();
}

void Lfo::Rewind() {
  chaos_.Reset();
  rewound_ = true;
  last_ = std::numeric_limits<float>::quiet_NaN();
  behind_ = 0.0f;
}

float Lfo::Next(Wave wave, const Shape& custom, float hz, float sample_rate, float smoothing,
                audio::LfoRun run) {
  const float before = lfo_.phase();
  // For the three that are ours, it only keeps the time: a triangle has no steps to round.
  float shared = lfo_.Next(Shared(wave), hz, sample_rate, smoothing, run);
  if (rewound_) shared = lfo_.Settle(Shared(wave), sample_rate, smoothing, run);
  rewound_ = false;
  float moved = lfo_.phase() - before;
  if (moved < 0.0f) moved += 1.0f;
  switch (wave) {
    case Wave::kSine:
      return std::sin(2.0f * std::numbers::pi_v<float> * lfo_.phase());
    case Wave::kChaos:
      return chaos_.Next(moved);
    case Wave::kCustom: {
      const float level = 2.0f * custom.At(lfo_.phase()) - 1.0f;
      // As audio::Lfo does: no slope moves this far in a sample, so it is a step. Never
      // from nowhere.
      if (std::abs(level - last_) > std::max(0.02f, 12.0f * moved)) behind_ += last_ - level;
      last_ = level;
      behind_ -= smoothing * behind_;
      return std::clamp(level + behind_, -1.0f, 1.0f);
    }
    default:
      return shared;
  }
}

}  // namespace multienvelope
