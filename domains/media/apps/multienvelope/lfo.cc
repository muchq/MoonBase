#include "domains/media/apps/multienvelope/lfo.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <utility>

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

bool Repeats(Wave wave) { return wave <= Wave::kSawDown || wave == Wave::kCustom; }

void Lfo::Restart() {
  lfo_.Restart();
  chaos_.Reset();
  struck_ = true;
  restarted_ = true;
}

void Lfo::Rewind() {
  chaos_.Reset();
  rewound_ = true;
  last_ = std::numeric_limits<float>::quiet_NaN();
  behind_ = 0.0f;
}

float Lfo::Next(Wave wave, const Shape& custom, float hz, float sample_rate, float smoothing,
                audio::LfoRun run) {
  const bool waiting = run == audio::LfoRun::kOnce && !struck_;
  if (waiting) lfo_.Finish();
  const float before = lfo_.phase();
  // For the three that are ours, it only keeps the time: a triangle has no steps to round.
  float shared = lfo_.Next(Shared(wave), hz, sample_rate, smoothing, run);
  if (rewound_ || waiting) shared = lfo_.Settle(Shared(wave), sample_rate, smoothing, run);
  rewound_ = false;
  const bool restarted = std::exchange(restarted_, false);
  float moved = lfo_.phase() - before;
  if (moved < 0.0f) moved += 1.0f;
  float level = 0.0f;
  bool stepped = restarted;
  switch (wave) {
    case Wave::kSine:
      level = std::sin(2.0f * std::numbers::pi_v<float> * lfo_.phase());
      break;
    case Wave::kChaos:
      level = chaos_.Next(moved);
      break;
    case Wave::kCustom:
      level = 2.0f * custom.At(lfo_.phase()) - 1.0f;
      // As audio::Lfo does: no slope moves this far in a sample, so it is a step.
      stepped = stepped || std::abs(level - last_) > std::max(0.02f, 12.0f * moved);
      break;
    default:
      last_ = shared;
      behind_ = 0.0f;
      return shared;
  }
  // Never from nowhere.
  if (stepped && !std::isnan(last_)) behind_ += last_ - level;
  last_ = level;
  behind_ -= smoothing * behind_;
  return std::clamp(level + behind_, -1.0f, 1.0f);
}

}  // namespace multienvelope
