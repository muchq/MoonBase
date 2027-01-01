#ifndef DOMAINS_MEDIA_LIBS_ENGINE_CURVE_H
#define DOMAINS_MEDIA_LIBS_ENGINE_CURVE_H

#include <cstdint>
#include <limits>
#include <map>
#include <string>
#include <vector>

#include "domains/media/libs/engine/timeline.h"

namespace engine {

struct Point {
  Tick at = 0;
  float value = 0.0f;

  bool operator==(const Point&) const = default;
};
// Goes in a straight line from each point to the next, and stays as it is before the first and
// after the last. Of two at once the second counts from there on, so they make a step.
using Curve = std::vector<Point>;
// Where one that has a point is at a tick. Its points are in order.
float ValueAt(const Curve& curve, double tick);

// By a plug-in's own ID for each of its parameters, from 0 to 1.
using ParameterCurves = std::map<std::string, Curve>;

// One that a plug-in lets a curve move.
struct Parameter {
  std::string id, name;
  float value = 0.0f;  // Where it was as the settings were last sent.

  bool operator==(const Parameter&) const = default;
};

// What one output of another plug-in adds to where the curve is, or the Mix. Its chain has
// `signals`.
struct Signal {
  enum class To : std::uint8_t { kVolume, kPan, kParameter };

  int from = 0;     // The number of that plug-in.
  int channel = 0;  // Among all of its outputs.
  To to = To::kVolume;
  std::string parameter = {};  // If it is to one. That needs a curve, if only of one point.
  float depth = 1.0f;          // Of the whole range, as the output is 1.

  bool operator==(const Signal&) const = default;
};

// What changes by itself as the song plays. An empty one leaves alone what it is for.
struct Curves {
  Curve volume = {}, pan = {};  // As Mix has them, of a track, a bus or all of kMix.
  ParameterCurves parameters = {};
  // These go on while the song stands still. Several to one add up, as far as its range goes.
  std::vector<Signal> signals = {};

  bool operator==(const Curves&) const = default;
};

// A curve at one tempo after another, for the audio thread.
class TimedCurve {
 public:
  // Between points, values are worked out this often, by the samples of the song. So they don't
  // depend on the blocks that it plays in, or on where it began.
  static constexpr int kStep = 64;

  // In any order, but of two at once the second is the later. It has at least one.
  TimedCurve(const Curve& curve, const TempoMap& tempo);

  // From one sample to another, without a corner or a step in between.
  struct Piece {
    std::int64_t begin = std::numeric_limits<std::int64_t>::min();
    std::int64_t end = std::numeric_limits<std::int64_t>::max();
    float first = 0.0f, last = 0.0f;  // At `begin`, and as it comes to `end`.

    float At(std::int64_t sample) const {
      if (first == last) return first;
      return first +
             (last - first) * static_cast<float>(sample - begin) / static_cast<float>(end - begin);
    }
  };
  // The one that has `sample`.
  Piece At(std::int64_t sample, const Samples& samples) const;

 private:
  struct Corner {
    double seconds;
    float value;
  };
  std::vector<Corner> corners_;
};

}  // namespace engine

#endif
