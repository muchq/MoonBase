#include "domains/media/apps/multienvelope/chaos.h"

#include <algorithm>
#include <cmath>

namespace multienvelope {
namespace {

// Once round takes it about this long, by its own clock.
constexpr double kTurn = 0.95;
// Longer steps than this lose its way.
constexpr double kLongestStep = 0.005;
constexpr int kMostSteps = 64;
// It stays within 20 of the middle, but for a step's worth.
constexpr double kReach = 20.0;

}  // namespace

void Chaos::Reset() {
  x_ = 1.0 + 0.37 * which_;
  y_ = 1.0;
  z_ = 20.0;
}

float Chaos::Next(float turns) {
  struct State {
    double x, y, z;
  };
  const auto slope = [](const State& at) {
    return State{10.0 * (at.y - at.x), at.x * (28.0 - at.z) - at.y, at.x * at.y - 8.0 / 3.0 * at.z};
  };
  const auto moved = [](const State& from, const State& by, double time) {
    return State{from.x + time * by.x, from.y + time * by.y, from.z + time * by.z};
  };
  const double time = kTurn * std::clamp(static_cast<double>(turns), 0.0, 1.0);
  const int steps = std::clamp(static_cast<int>(std::ceil(time / kLongestStep)), 1, kMostSteps);
  const double step = std::min(time / steps, kLongestStep);
  // Runge and Kutta's fourth-order steps, so that it goes the same way for longer at any
  // sample rate.
  for (int i = 0; i < steps; ++i) {
    const State at{x_, y_, z_};
    const State first = slope(at), second = slope(moved(at, first, 0.5 * step)),
                third = slope(moved(at, second, 0.5 * step)),
                fourth = slope(moved(at, third, step));
    x_ += step / 6.0 * (first.x + 2.0 * second.x + 2.0 * third.x + fourth.x);
    y_ += step / 6.0 * (first.y + 2.0 * second.y + 2.0 * third.y + fourth.y);
    z_ += step / 6.0 * (first.z + 2.0 * second.z + 2.0 * third.z + fourth.z);
  }
  if (!std::isfinite(x_ + y_ + z_)) Reset();
  return static_cast<float>(std::clamp(x_ / kReach, -1.0, 1.0));
}

}  // namespace multienvelope
