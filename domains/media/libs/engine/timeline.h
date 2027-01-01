#ifndef DOMAINS_MEDIA_LIBS_ENGINE_TIMELINE_H
#define DOMAINS_MEDIA_LIBS_ENGINE_TIMELINE_H

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

namespace engine {

// Where something is in a song, whatever its tempo.
using Tick = std::int64_t;
inline constexpr Tick kTicksPerBeat = 960;

struct Note {
  Tick start = 0, length = 0;
  std::uint8_t key = 60, velocity = 100;

  bool operator==(const Note&) const = default;
};

// From here to the next.
struct Tempo {
  Tick at = 0;
  double bpm = 120;

  bool operator==(const Tempo&) const = default;
};

// A time signature, from here to the next. A beat is a quarter everywhere else, whatever this says.
struct Meter {
  Tick at = 0;
  int beats = 4, unit = 4;

  bool operator==(const Meter&) const = default;
};

struct Loop {
  Tick start = 0, end = 0;

  bool operator==(const Loop&) const = default;
};
// One that is shorter doesn't loop.
inline constexpr Tick kShortestLoop = kTicksPerBeat / 32;

// What all of a song's tracks share.
struct Timeline {
  std::vector<Tempo> tempo = {};
  std::optional<Loop> loop = {};
  std::vector<Meter> meters = {};
  bool metronome = false;

  bool operator==(const Timeline&) const = default;
};

// Between ticks and seconds from the start of the song.
class TempoMap {
 public:
  // One tempo, from here until the next.
  struct Stretch {
    double tick, seconds, bpm;
    double SecondsPerTick() const { return 60.0 / bpm / static_cast<double>(kTicksPerBeat); }
  };
  static constexpr double kSlowest = 10, kFastest = 999;

  // In any order. The first also counts for what is before it, and without any it is 120.
  explicit TempoMap(std::vector<Tempo> tempo = {});

  double SecondsAt(double tick) const;
  double TickAt(double seconds) const;
  // In order. The first begins at 0.
  const std::vector<Stretch>& stretches() const { return stretches_; }

 private:
  std::vector<Stretch> stretches_;
};

// Counts the samples of a song from a place in it.
struct Samples {
  double origin = 0.0;  // In seconds, where the first one is.
  double rate = 48000;

  bool operator==(const Samples&) const = default;

  // The one that this lands on, which is before 0 if it is before that place.
  std::int64_t Of(double seconds) const {
    constexpr double kNever = 1e15;  // Notes can be further away than samples can be counted.
    return static_cast<std::int64_t>(
        std::floor(std::clamp((seconds - origin) * rate, -kNever, kNever) + kHalf));
  }
  // What is this far before a sample still lands on it. A bit more than half, so that what is
  // halfway between two always lands on the second, whatever is lost in the sums.
  static constexpr double kHalf = 0.5 + 1e-6;
};

// Where the beats of each bar are, as its time signature counts them.
class MeterMap {
 public:
  // In any order. The first also counts for what is before it, the last of two in one place wins,
  // and without any it is 4/4. Each begins a bar, even if that cuts the last one short.
  explicit MeterMap(std::vector<Meter> meters = {});

  struct Beat {
    Tick at;
    bool first;  // Of its bar.
  };
  // The first one that isn't before `tick`.
  Beat Next(Tick tick) const;
  const Meter& At(Tick tick) const;
  struct Bar {
    Tick start, end;
    int number;  // From 1.
  };
  // The one that `tick` is in.
  Bar BarAt(Tick tick) const;
  static Tick TicksPerBeat(const Meter& meter) { return 4 * kTicksPerBeat / meter.unit; }

 private:
  std::vector<Meter> meters_;  // In order. The first begins at 0.
};

}  // namespace engine

#endif
