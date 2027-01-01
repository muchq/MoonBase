#ifndef DOMAINS_MEDIA_APPS_MULTIENVELOPE_SHAPE_H
#define DOMAINS_MEDIA_APPS_MULTIENVELOPE_SHAPE_H

#include <array>
#include <cstddef>
#include <span>

namespace multienvelope {

struct Point {
  float x;            // 0..1, and never left of the point before.
  float y;            // 0..1
  float bend = 0.0f;  // -1..1, of the stretch to the next point. Under 0 it moves most at first.

  bool operator==(const Point&) const = default;
};

// How far a stretch from `from` to `to` has got, `along` it.
float Bent(float from, float to, float along, float bend);
// How far along it that stretch is at `level`: 0 for one that never gets there.
float AlongAt(float from, float to, float level, float bend);

// A curve through points from left to right, which a hand can draw: what a custom
// envelope or LFO plays. It always starts at 0 and ends at 1, and is small enough to copy
// on the audio thread.
class Shape {
 public:
  static constexpr int kMost = 48;  // Points.
  static constexpr int kGrid = 32;  // The places across it that a line drawn by hand keeps to.
  static constexpr int kNone = -1;

  // Flat along the bottom.
  Shape() : Shape(std::span<const Point>(), kNone) {}
  // Whatever these are, it is a shape: what is out of range or out of order is moved in,
  // and what is over kMost is left out.
  Shape(std::span<const Point> points, int hold);
  Shape(std::initializer_list<Point> points, int hold = kNone)
      : Shape(std::span<const Point>(points.begin(), points.size()), hold) {}

  int size() const { return size_; }
  const Point& operator[](int point) const { return points_[static_cast<size_t>(point)]; }
  // The point where an envelope waits for its keys to come up, or kNone.
  int hold() const { return hold_; }

  float At(float x) const;

  // Each of these leaves it a shape. A point to change that isn't there changes nothing.

  // Returns which point it has become, or kNone with no room for it.
  int Add(float x, float y);
  // An end stays at its end, and the rest between their neighbours.
  void Move(int point, float x, float y);
  // Not an end.
  void Remove(int point);
  void Bend(int point, float bend);
  // Holds at this point, or if it did already, nowhere. Not at an end.
  void Hold(int point);
  // A straight line by hand, over whatever was between its ends.
  void Draw(float from_x, float from_y, float to_x, float to_y);

  bool operator==(const Shape& other) const;

 private:
  std::array<Point, kMost> points_;
  int size_ = 0;
  int hold_ = kNone;
};

}  // namespace multienvelope

#endif
