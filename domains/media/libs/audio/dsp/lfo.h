#ifndef DOMAINS_MEDIA_LIBS_AUDIO_DSP_LFO_H
#define DOMAINS_MEDIA_LIBS_AUDIO_DSP_LFO_H

#include <array>
#include <cstdint>
#include <optional>
#include <random>

#include "domains/media/libs/audio/dsp/song.h"

namespace audio {

// What the LFO does each cycle. From kRandom on, no two cycles are the same.
enum class LfoShape : std::uint8_t {
  kTriangle,
  kSquare,
  kSawUp,
  kSawDown,
  kRandom,  // A sample and hold: a new level each time.
  kSmooth,  // Glides from each of those to the next.
  kPerlin,  // Perlin noise: it wanders, and never settles into steps.
  kWalk,    // A new level that is never far from the last.
  kCoin,    // All the way up or all the way down.
};
// As a player reads them, in order.
inline constexpr std::array kLfoShapes{"Triangle", "Square", "Saw Up", "Saw Down", "S & H",
                                       "Smooth",   "Perlin", "Walk",   "Coin Flip"};

// What a note does to it.
enum class LfoRun : std::uint8_t {
  kFree,  // Nothing.
  kNote,  // Starts a cycle.
  kOnce,  // Starts one, and it stays where that ends.
};
inline constexpr std::array kLfoRuns{"Free", "Note", "Once"};

// Swings between -1 and 1.
class Lfo {
 public:
  // Each `which` has random levels of its own.
  explicit Lfo(int which);
  Lfo() : Lfo(0) {}

  // The next sample. `smoothing` is how much of a jump to cover in each, so that
  // no shape clicks.
  float Next(LfoShape shape, float hz, float sample_rate, float smoothing,
             LfoRun run = LfoRun::kFree);

  // Starts a new cycle, for a note. Whatever is random has a new level in it.
  void Restart();

  // To the end of a cycle, where one that plays once stays.
  void Finish();

  // The last sample again, for a sound that starts now. With a song to follow, it
  // is as far into a jump as if the song had played up to here, whatever really did.
  float Settle(LfoShape shape, float sample_rate, float smoothing, LfoRun run = LfoRun::kFree);

  // Keeps time with a song from the next sample on: a cycle lasts one of
  // kNoteLengths, whatever `hz` says. While the song plays, its position alone says
  // where the LFO is. The first length lets go.
  // One that notes start only takes the length.
  void Follow(const Song& song, int length, LfoRun run = LfoRun::kFree);

  // Where it is in its cycle, 0..1.
  float phase() const { return static_cast<float>(phase_); }

 private:
  using Levels = std::array<float, 5>;

  // The levels random holds in a cycle of the song, the three before it and the next.
  Levels SongsLevels(std::int64_t cycle) const;
  static float Swing(LfoShape shape, float phase, const Levels& levels);
  float Draw();
  void Advance();

  std::int64_t apart_;      // From where another finds its levels for a song.
  double phase_ = 0.0;      // A float loses time at slow rates.
  std::int64_t cycle_ = 0;  // Since the start of the song.
  std::optional<double> synced_hz_;
  std::minstd_rand random_;
  Levels levels_;        // Of this cycle, and those round it.
  float last_ = 0.0f;    // Where the shape was, jumps and all.
  float behind_ = 0.0f;  // Left to cover since it jumped.
};

}  // namespace audio

#endif
