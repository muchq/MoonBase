#ifndef DOMAINS_MEDIA_LIBS_ENGINE_SOUNDS_AHEAD_H
#define DOMAINS_MEDIA_LIBS_ENGINE_SOUNDS_AHEAD_H

#include <cstdint>
#include <memory>
#include <vector>

#include "domains/media/libs/engine/long_sound.h"
#include "domains/media/libs/engine/sound_player.h"
#include "domains/media/libs/engine/timeline.h"

namespace engine {

// How far from where a song plays its pieces are kept, in seconds. Those behind it are for sound
// that is late.
inline constexpr double kAhead = 4.0, kBehind = 3.0;

// A piece that a part of a song plays.
struct Ahead {
  double wait;  // How long after the start of that part, in seconds.
  std::shared_ptr<LongSound> sound;
  std::int64_t piece;
};

// Adds those that `sounds` play for `length` seconds from `from` on. Some may come twice.
void AddAhead(const std::vector<PlacedSound>& sounds, const TempoMap& tempo, double from,
              double length, std::vector<Ahead>& to);

// Lets go of every other piece of `sounds`. Those that are kept needn't be there yet.
void KeepOnly(const std::vector<Ahead>& kept,
              const std::vector<std::shared_ptr<LongSound>>& sounds);

}  // namespace engine

#endif
