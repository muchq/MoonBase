#include "domains/media/apps/multienvelope/envelope.h"

#include <algorithm>
#include <cmath>

namespace multienvelope {
namespace {

float Last(const Shape& shape) { return shape[shape.size() - 1].y; }

// How many samples the stretch after a point lasts.
double Samples(const Timed& timed, int point, float sample_rate) {
  const double width = static_cast<double>(timed.shape[point + 1].x) - timed.shape[point].x;
  return width * std::max(timed.seconds, 0.0f) * sample_rate;
}

}  // namespace

Timed ShapeOf(const Adsr& adsr) {
  const float attack = std::max(adsr.attack_s, 0.0f), decay = std::max(adsr.decay_s, 0.0f);
  const float seconds = attack + decay + std::max(adsr.release_s, 0.0f);
  const auto place = [&](float at) { return seconds > 0.0f ? at / seconds : 0.0f; };
  return {Shape({{0.0f, 0.0f, adsr.attack_bend},
                 {place(attack), 1.0f, adsr.decay_bend},
                 {place(attack + decay), adsr.sustain, adsr.release_bend},
                 {1.0f, 0.0f}},
                2),
          seconds};
}

void Envelope::Reset() { *this = Envelope(); }

void Envelope::Strike(const Timed& timed, float) {
  const auto& shape = timed.shape;
  const float rest = Last(shape);
  const float from = level_ < 0.0f ? rest : level_;
  keys_ = true;
  stage_ = Stage::kPlaying;
  point_ = 0;
  along_ = 0.0;
  offset_ = 0.0f;
  if (shape[0].y != rest) return;
  const int end = shape.hold() == Shape::kNone ? shape.size() - 1 : shape.hold();
  for (int point = 0; point < end; ++point) {
    const float before = shape[point].y, after = shape[point + 1].y;
    if ((from - before) * (from - after) > 0.0f) continue;
    point_ = point;
    along_ = AlongAt(before, after, from, shape[point].bend);
    return;
  }
}

void Envelope::Release(const Timed& timed, float sample_rate) {
  keys_ = false;
  const int hold = timed.shape.hold();
  if (stage_ == Stage::kRest || hold == Shape::kNone) return;
  if (stage_ == Stage::kPlaying && point_ >= hold) return;
  const float from = level_ < 0.0f ? timed.shape[hold].y : level_;
  stage_ = Stage::kPlaying;
  point_ = hold;
  along_ = 0.0;
  offset_ = from - timed.shape[hold].y;
  const double left = (1.0 - timed.shape[hold].x) * std::max(timed.seconds, 0.0f) * sample_rate;
  closing_ = std::abs(offset_) / static_cast<float>(std::max(left, 1.0));
}

float Envelope::Next(const Timed& timed, float sample_rate) {
  const auto& shape = timed.shape;
  if (stage_ == Stage::kHolding) {
    // The shape can change under it.
    if (shape.hold() == Shape::kNone) {
      stage_ = Stage::kPlaying;
    } else {
      point_ = shape.hold();
    }
  }
  float level = 0.0f;
  while (true) {
    if (stage_ == Stage::kRest || point_ >= shape.size() - 1) {
      stage_ = Stage::kRest;
      level = Last(shape);
      break;
    }
    if (keys_ && point_ == shape.hold()) stage_ = Stage::kHolding;
    if (stage_ == Stage::kHolding) {
      level = shape[point_].y;
      break;
    }
    const double samples = Samples(timed, point_, sample_rate);
    // Half a sample short is the rounding of a stretch that is over.
    if (samples <= 0.0 || along_ > 1.0 - 0.5 / samples) {
      ++point_;
      along_ = 0.0;
      continue;
    }
    level = Bent(shape[point_].y, shape[point_ + 1].y, static_cast<float>(along_),
                 shape[point_].bend);
    along_ += 1.0 / samples;
    break;
  }
  level_ = std::clamp(level + offset_, 0.0f, 1.0f);
  offset_ = offset_ > 0.0f ? std::max(offset_ - closing_, 0.0f) : std::min(offset_ + closing_, 0.0f);
  return level_;
}

float Envelope::place() const {
  return stage_ == Stage::kRest ? -1.0f : static_cast<float>(point_ + std::min(along_, 1.0));
}

}  // namespace multienvelope
