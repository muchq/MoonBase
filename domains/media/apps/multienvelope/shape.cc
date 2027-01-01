#include "domains/media/apps/multienvelope/shape.h"

#include <algorithm>
#include <cmath>

namespace multienvelope {
namespace {

constexpr float kSteepest = 6.0f;  // How far a whole bend is from a line.
constexpr float kStraight = 1e-4f;

// Not a number counts as the low end.
float Within(float value, float low, float high) {
  return std::isnan(value) ? low : std::clamp(value, low, high);
}

float PlaceOf(int line) { return static_cast<float>(line) / static_cast<float>(Shape::kGrid); }

}  // namespace

float Bent(float from, float to, float along, float bend) {
  const float steep = kSteepest * bend;
  const float share =
      std::abs(steep) < kStraight ? along : std::expm1(steep * along) / std::expm1(steep);
  return from + (to - from) * share;
}

float AlongAt(float from, float to, float level, float bend) {
  if (from == to) return 0.0f;
  const float share = (level - from) / (to - from);
  if (!(share > 0.0f && share <= 1.0f)) return 0.0f;
  const float steep = kSteepest * bend;
  return std::abs(steep) < kStraight ? share : std::log1p(share * std::expm1(steep)) / steep;
}

Shape::Shape(std::span<const Point> points, int hold) {
  const auto take = [&](const Point& point) {
    const float left = size_ == 0 ? 0.0f : points_[static_cast<size_t>(size_ - 1)].x;
    const Point taken{size_ == 0 ? 0.0f : Within(point.x, left, 1.0f), Within(point.y, 0.0f, 1.0f),
                      std::isnan(point.bend) ? 0.0f : Within(point.bend, -1.0f, 1.0f)};
    points_[static_cast<size_t>(size_)] = taken;
    ++size_;
  };
  for (const auto& point : points.first(std::min(points.size(), size_t{kMost}))) take(point);
  if (size_ == 0) take({0.0f, 0.0f});
  if (size_ == 1) take(points_[0]);
  auto& last = points_[static_cast<size_t>(size_ - 1)];
  last.x = 1.0f;
  last.bend = 0.0f;  // It has no stretch after it.
  if (hold > 0 && hold < size_ - 1) hold_ = hold;
}

float Shape::At(float x) const {
  int before = 0;
  while (before < size_ - 1 && (*this)[before + 1].x <= x) ++before;
  const auto& from = (*this)[before];
  if (before == size_ - 1 || !(x > from.x)) return from.y;
  const auto& to = (*this)[before + 1];
  return Bent(from.y, to.y, (x - from.x) / (to.x - from.x), from.bend);
}

int Shape::Add(float x, float y) {
  if (size_ == kMost) return kNone;
  x = Within(x, 0.0f, 1.0f);
  int place = 1;
  while (place < size_ - 1 && (*this)[place].x <= x) ++place;
  const auto at = points_.begin() + place;
  std::copy_backward(at, points_.begin() + size_, points_.begin() + size_ + 1);
  *at = {x, Within(y, 0.0f, 1.0f)};
  ++size_;
  if (hold_ >= place) ++hold_;
  return place;
}

void Shape::Move(int point, float x, float y) {
  if (point < 0 || point >= size_) return;
  auto& moved = points_[static_cast<size_t>(point)];
  moved.y = Within(y, 0.0f, 1.0f);
  if (point > 0 && point < size_ - 1)
    moved.x = Within(x, (*this)[point - 1].x, (*this)[point + 1].x);
}

void Shape::Remove(int point) {
  if (point <= 0 || point >= size_ - 1) return;
  std::copy(points_.begin() + point + 1, points_.begin() + size_, points_.begin() + point);
  --size_;
  if (hold_ == point) {
    hold_ = kNone;
  } else if (hold_ > point) {
    --hold_;
  }
}

void Shape::Bend(int point, float bend) {
  if (point < 0 || point >= size_ - 1) return;
  points_[static_cast<size_t>(point)].bend = Within(bend, -1.0f, 1.0f);
}

void Shape::Hold(int point) {
  if (point <= 0 || point >= size_ - 1) return;
  hold_ = hold_ == point ? kNone : point;
}

void Shape::Draw(float from_x, float from_y, float to_x, float to_y) {
  const auto line = [](float x) {
    return static_cast<int>(std::lround(Within(x, 0.0f, 1.0f) * static_cast<float>(kGrid)));
  };
  const int from = line(from_x), to = line(to_x);
  const int first = std::min(from, to), last = std::max(from, to);
  for (int point = size_ - 2; point > 0; --point)
    if (const float x = (*this)[point].x; x >= PlaceOf(first) && x <= PlaceOf(last)) Remove(point);
  for (int at = first; at <= last; ++at) {
    const float along =
        from == to ? 1.0f : static_cast<float>(at - from) / static_cast<float>(to - from);
    const float y = std::lerp(from_y, to_y, along);
    if (at == 0 || at == kGrid) {
      Move(at == 0 ? 0 : size_ - 1, 0.0f, y);
    } else {
      Add(PlaceOf(at), y);
    }
  }
  // Straight from its first place, whatever was there.
  if (first == 0 && last > 0) Bend(0, 0.0f);
}

bool Shape::operator==(const Shape& other) const {
  return size_ == other.size_ && hold_ == other.hold_ &&
         std::equal(points_.begin(), points_.begin() + size_, other.points_.begin());
}

}  // namespace multienvelope
