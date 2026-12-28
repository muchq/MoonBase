#ifndef DOMAINS_MEDIA_LIBS_AUDIO_DSP_OSCILLATOR_H
#define DOMAINS_MEDIA_LIBS_AUDIO_DSP_OSCILLATOR_H

#include <cstdint>

namespace audio {

enum class Wave : std::uint8_t { kSaw, kPulse, kTriangle, kSine };

// One cycle of `wave` at phase [0, 1), without band-limiting. `width` is the
// high part of a pulse.
float WaveShape(Wave wave, double phase, float width);

// Makes a wave without the aliasing its jumps would add. It runs one sample
// behind, since smoothing a jump also changes the sample before it.
class Oscillator {
 public:
  // Starts `phase` of the way through a cycle, [0, 1).
  void Reset(double phase = 0.0);
  // Moves on by `increment` of a cycle, up to half, with the pulse now `width`.
  float Next(Wave wave, float increment, float width);

 private:
  // Smooths a jump of `height`, `ago` of a sample before now.
  void Step(float height, float ago);

  double phase_ = 0.0;  // A float drifts on low notes.
  float width_ = 0.5f;
  float held_ = 0.0f;  // The sample before this one, to be returned next.
  float correction_ = 0.0f;
};

}  // namespace audio

#endif
