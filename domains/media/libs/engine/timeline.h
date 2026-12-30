#ifndef DOMAINS_MEDIA_LIBS_ENGINE_TIMELINE_H
#define DOMAINS_MEDIA_LIBS_ENGINE_TIMELINE_H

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

}  // namespace engine

#endif
