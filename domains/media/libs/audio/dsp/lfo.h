#ifndef DOMAINS_MEDIA_LIBS_AUDIO_DSP_LFO_H
#define DOMAINS_MEDIA_LIBS_AUDIO_DSP_LFO_H

#include <cstdint>
#include <random>

namespace audio {

// What the LFO does each cycle. Random is a sample and hold: a new level each time.
enum class LfoShape : std::uint8_t { kTriangle, kSquare, kSawUp, kSawDown, kRandom };

// Swings between -1 and 1.
class Lfo {
 public:
  // The next sample. `smoothing` is how much of a jump to cover in each, so that
  // no shape clicks.
  float Next(LfoShape shape, float hz, float sample_rate, float smoothing);

  // Where it is in its cycle, 0..1.
  float phase() const { return static_cast<float>(phase_); }

 private:
  float Draw();

  double phase_ = 0.0;                      // A float loses time at slow rates.
  std::minstd_rand random_{1'000'000'007};  // A small seed starts with small numbers.
  float held_ = Draw();                     // What the random shape is at.
  float last_ = 0.0f;                       // Where the shape was, jumps and all.
  float behind_ = 0.0f;                     // Left to cover since it jumped.
};

}  // namespace audio

#endif
