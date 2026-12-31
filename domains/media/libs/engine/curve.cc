#include "domains/media/libs/engine/curve.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace engine {

TimedCurve::TimedCurve(const Curve& curve, const TempoMap& tempo) {
  auto points = curve;
  std::ranges::stable_sort(points, {}, &Point::at);
  const auto& stretches = tempo.stretches();
  auto change = stretches.begin();
  for (size_t i = 0; i < points.size(); ++i) {
    const auto at = static_cast<double>(points[i].at);
    // In seconds it bends wherever the tempo changes.
    for (; change != stretches.end() && change->tick < at; ++change) {
      if (i == 0) continue;
      const auto last = static_cast<double>(points[i - 1].at);
      if (change->tick <= last) continue;
      const auto part = static_cast<float>((change->tick - last) / (at - last));
      const float from = points[i - 1].value;
      corners_.push_back({change->seconds, from + (points[i].value - from) * part});
    }
    corners_.push_back({tempo.SecondsAt(at), points[i].value});
  }
}

TimedCurve::Piece TimedCurve::At(std::int64_t sample, const Samples& samples) const {
  Piece piece;
  const auto next = std::ranges::partition_point(
      corners_, [&](const auto& corner) { return samples.Of(corner.seconds) <= sample; });
  if (next != corners_.end()) piece.end = samples.Of(next->seconds);
  if (next == corners_.begin()) {
    piece.first = piece.last = next->value;
    return piece;
  }
  const auto last = std::prev(next);
  piece.begin = samples.Of(last->seconds);
  piece.first = piece.last = last->value;
  if (next == corners_.end() || next->value == last->value) return piece;
  const Piece whole{piece.begin, piece.end, last->value, next->value};
  const auto place = sample + std::llround(samples.origin * samples.rate);
  const std::int64_t step = sample - ((place % kStep) + kStep) % kStep;
  piece.begin = std::max(whole.begin, step);
  piece.end = std::min(whole.end, step + kStep);
  piece.first = whole.At(piece.begin);
  piece.last = whole.At(piece.end);
  return piece;
}

float ValueAt(const Curve& curve, double tick) {
  const auto next = std::ranges::upper_bound(
      curve, tick, {}, [](const Point& point) { return static_cast<double>(point.at); });
  if (next == curve.begin()) return next->value;
  const auto& last = *std::prev(next);
  if (next == curve.end()) return last.value;
  const auto from = static_cast<double>(last.at), to = static_cast<double>(next->at);
  return last.value + (next->value - last.value) * static_cast<float>((tick - from) / (to - from));
}

}  // namespace engine
