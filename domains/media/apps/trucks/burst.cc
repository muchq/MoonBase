#include "domains/media/apps/trucks/burst.h"

#include <algorithm>
#include <cmath>

namespace trucks {
namespace {

constexpr float kQuickest = 0.0005f;  // An attack any shorter would click.
constexpr float kShortest = 0.001f;   // A decay.
constexpr float kLongest = 20.0f;

int Last(const Contour& contour) { return static_cast<int>(std::lround(contour.hits)) - 1; }

float Strength(const Contour& contour, int hit) {
  return std::pow(contour.bounce, static_cast<float>(hit));
}

// One that another follows has to be done by then.
Stages StagesOf(const Contour& contour, int hit, float strength, float stretch = 1.0f) {
  Stages stages{std::max(contour.attack_s, kQuickest), contour.hold_s,
                std::clamp(stretch * contour.decay_s, kShortest, kLongest)};
  if (hit >= Last(contour)) return stages;
  const float room = contour.gap_s * strength;
  stages.rise = std::min(stages.rise, room / 2.0f);
  stages.fall = std::min(stages.fall, room - stages.rise);
  stages.hold = std::min(stages.hold, room - stages.rise - stages.fall);
  return stages;
}

// Of one hit, before how hard it is.
float Level(const Stages& stages, float curve, float seconds) {
  if (seconds < stages.rise) return seconds / stages.rise;
  const float falling = seconds - stages.rise - stages.hold;
  return falling <= 0.0f ? 1.0f : Fall(falling / stages.fall, curve);
}

}  // namespace

float Fall(float along, float curve) {
  if (along >= 1.0f) return 0.0f;
  const float steep = 8.0f * curve;
  if (std::abs(steep) < 0.01f) return 1.0f - along;
  const float end = std::exp(-steep);
  return (std::exp(-steep * along) - end) / (1.0f - end);
}

float StartOf(const Contour& contour, int hit) {
  float start = 0.0f;
  for (int i = 0; i < hit; ++i) start += contour.gap_s * Strength(contour, i);
  return start;
}

float Length(const Contour& contour) {
  const int last = Last(contour);
  const Stages stages = StagesOf(contour, last, Strength(contour, last));
  return StartOf(contour, last) + stages.rise + stages.hold + stages.fall;
}

float LevelAt(const Contour& contour, float seconds) {
  int hit = 0;
  float strength = 1.0f;
  for (const int last = Last(contour); hit < last; ++hit) {
    const float gap = contour.gap_s * strength;
    if (seconds < gap) break;
    seconds -= gap;
    strength *= contour.bounce;
  }
  return strength * Level(StagesOf(contour, hit, strength), contour.curve, seconds);
}

float Burst::Remaining(float stretch) const {
  if (!sounding_) return 0.0f;
  const Stages stages = StagesOf(contour_, last_, Strength(contour_, last_), stretch);
  return StartOf(contour_, last_) - StartOf(contour_, hit_) - static_cast<float>(seconds_) +
         stages.rise + stages.hold + stages.fall;
}

void Burst::Strike(const Contour& contour) {
  contour_ = contour;
  sounding_ = true;
  hit_ = 0;
  last_ = Last(contour);
  stretch_ = 0.0f;
  seconds_ = 0.0;
  strength_ = 1.0f;
  from_ = level_;
}

float Burst::Next(float sample_rate, float stretch) {
  if (!sounding_) return level_ = 0.0f;
  if (stretch != stretch_) {
    stretch_ = stretch;
    stages_ = StagesOf(contour_, hit_, strength_, stretch);
  }
  const auto now = static_cast<float>(seconds_);
  level_ = strength_ * Level(stages_, contour_.curve, now);
  if (hit_ == 0 && now < stages_.rise) level_ = std::lerp(from_, 1.0f, level_);

  seconds_ += 1.0 / static_cast<double>(sample_rate);
  if (hit_ == last_) {
    sounding_ = static_cast<float>(seconds_) < stages_.rise + stages_.hold + stages_.fall;
    return level_;
  }
  if (const auto gap = static_cast<double>(contour_.gap_s * strength_); seconds_ >= gap) {
    seconds_ -= gap;
    strength_ = Strength(contour_, ++hit_);
    stages_ = StagesOf(contour_, hit_, strength_, stretch);
  }
  return level_;
}

}  // namespace trucks
