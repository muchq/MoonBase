#ifndef DOMAINS_MEDIA_APPS_MULTIENVELOPE_LFO_H
#define DOMAINS_MEDIA_APPS_MULTIENVELOPE_LFO_H

#include <array>
#include <cstdint>
#include <limits>

#include "domains/media/apps/multienvelope/chaos.h"
#include "domains/media/apps/multienvelope/shape.h"
#include "domains/media/libs/audio/dsp/lfo.h"
#include "domains/media/libs/audio/dsp/song.h"

namespace multienvelope {

// What an LFO does each cycle. Projects store the order: only add to the end.
enum class Wave : std::uint8_t {
  kSine,
  kTriangle,
  kSquare,
  kSawUp,
  kSawDown,
  kRandom,
  kSmooth,
  kPerlin,
  kWalk,
  kCoin,
  kChaos,   // See chaos.h. A cycle is once round it, about.
  kCustom,  // A shape drawn by hand, from its bottom to its top.
};
inline constexpr std::array kWaves{"Sine",     "Triangle",  "Square", "Saw Up",
                                   "Saw Down", "S & H",     "Smooth", "Perlin",
                                   "Walk",     "Coin Flip", "Chaos",  "Custom"};

// Whether every cycle is the same, so that one of them is a picture of it.
bool Repeats(Wave wave);

// audio::Lfo, and three waves more. Swings between -1 and 1.
class Lfo {
 public:
  // Each `which` has random levels and a chaos of its own.
  explicit Lfo(int which) : lfo_(which), chaos_(which) {}

  // As audio::Lfo's, of which `smoothing` rounds a step in the custom shape too. One that plays
  // once waits for its first note where a cycle ends.
  float Next(Wave wave, const Shape& custom, float hz, float sample_rate, float smoothing,
             audio::LfoRun run = audio::LfoRun::kFree);
  // For a note. Chaos goes back to where it started, and a sine to nothing: both are eased
  // into, as a step is.
  void Restart();
  void Follow(const audio::Song& song, int length, audio::LfoRun run = audio::LfoRun::kFree) {
    lfo_.Follow(song, length, run);
  }
  // The song is somewhere it didn't play up to. Chaos can't be worked out from where that
  // is, so it starts again: from any one place, it then plays the same every time. The shared
  // waves are as far into a step as if the song had played up to here, and a custom shape is
  // on its curve, with nothing left of a step before.
  void Rewind();

  float phase() const { return lfo_.phase(); }

 private:
  audio::Lfo lfo_;
  Chaos chaos_;
  bool rewound_ = false;    // And not played since.
  bool struck_ = false;     // Ever, by a note.
  bool restarted_ = false;  // And not played since.
  // Where it was, steps and all. Nowhere, before it has played.
  float last_ = std::numeric_limits<float>::quiet_NaN();
  float behind_ = 0.0f;  // Left to cover since it stepped.
};

}  // namespace multienvelope

#endif
