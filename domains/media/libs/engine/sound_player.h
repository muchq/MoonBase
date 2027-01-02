#ifndef DOMAINS_MEDIA_LIBS_ENGINE_SOUND_PLAYER_H
#define DOMAINS_MEDIA_LIBS_ENGINE_SOUND_PLAYER_H

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

#include "domains/media/libs/engine/nonblocking.h"
#include "domains/media/libs/engine/recording.h"
#include "domains/media/libs/engine/timeline.h"

namespace engine {

// A Sound with what is in its file.
struct PlacedSound {
  std::shared_ptr<const Recording> recording;
  Tick at, length;
  double from = 0.0;
  bool repeats = false;
};

// What one track plays, in seconds, so that the audio thread needn't look up the tempo.
struct TimedSounds {
  TimedSounds(std::vector<PlacedSound> sounds, const TempoMap& tempo);

  struct Each {
    std::shared_ptr<const Recording> recording;
    double start, end, from;
    bool repeats;
  };
  std::vector<Each> all;     // In the order that they start.
  std::vector<double> ends;  // The latest of each and those before it.
};

// Plays one track's sounds. Each begins and ends on its sample, whatever the blocks. Where one is
// cut, or the song jumps or stops, what would have gone on dies away at once but without a click.
// What begins at the start of its file is left as sharp as it is. For the audio thread.
class SoundPlayer {
 public:
  // Adds the next `samples` to both sides of `to`. The first is `first` of the song as `by` counts
  // them, if that `plays`. `edit` is another for each new `sounds`. Returns whether all of it was
  // in memory. What isn't is silent.
  bool Play(const TimedSounds& sounds, int edit, std::int64_t first, const Samples& by, bool plays,
            float* const* to, int samples) ENGINE_NONBLOCKING;

 private:
  using Sides = std::array<float, 2>;

  bool plays_ = false, lacks_ = false;  // At the end of the last.
  int edit_ = 0;
  Samples by_;
  std::int64_t next_ = 0;  // Where it is if the song goes on.
  Sides ahead_{};          // What would sound there if nothing that sounds ended.
  Sides left_{};           // Of what was cut, as it dies away.
};

}  // namespace engine

#endif
