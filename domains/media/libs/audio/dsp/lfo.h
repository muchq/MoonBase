#ifndef DOMAINS_MEDIA_LIBS_AUDIO_DSP_LFO_H
#define DOMAINS_MEDIA_LIBS_AUDIO_DSP_LFO_H

#include <cstdint>
#include <optional>
#include <random>

#include "domains/media/libs/audio/dsp/song.h"

namespace audio {

// What the LFO does each cycle. Random is a sample and hold: a new level each time.
enum class LfoShape : std::uint8_t { kTriangle, kSquare, kSawUp, kSawDown, kRandom };

// Swings between -1 and 1.
class Lfo {
 public:
  // The next sample. `smoothing` is how much of a jump to cover in each, so that
  // no shape clicks.
  float Next(LfoShape shape, float hz, float sample_rate, float smoothing);

  // The last sample again, for a sound that starts now. With a song to follow, it
  // is as far into a jump as if the song had played up to here, whatever really did.
  float Settle(LfoShape shape, float sample_rate, float smoothing);

  // Keeps time with a song from the next sample on: a cycle lasts one of
  // kNoteLengths, whatever `hz` says. While the song plays, its position alone says
  // where the LFO is. The first length lets go.
  void Follow(const Song& song, int length);

  // Where it is in its cycle, 0..1.
  float phase() const { return static_cast<float>(phase_); }

 private:
  float Draw();

  double phase_ = 0.0;      // A float loses time at slow rates.
  std::int64_t cycle_ = 0;  // Since the start of the song.
  std::optional<double> synced_hz_;
  std::minstd_rand random_{1'000'000'007};  // A small seed starts with small numbers.
  float held_ = Draw();                     // What the random shape is at.
  float last_ = 0.0f;                       // Where the shape was, jumps and all.
  float behind_ = 0.0f;                     // Left to cover since it jumped.
};

}  // namespace audio

#endif
