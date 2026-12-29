#ifndef DOMAINS_MEDIA_LIBS_AUDIO_DSP_AMPLITUDE_H
#define DOMAINS_MEDIA_LIBS_AUDIO_DSP_AMPLITUDE_H

#include <array>
#include <cstddef>

namespace audio {

// How loud a sound is at each instant. For a steady tone that is the height of its
// wave, from 20 Hz to 20 kHz, and it doesn't ripple along with the wave. So what is
// turned down by it can move quickly and still leave a bass note clean.
class Amplitude {
 public:
  void Prepare(float sample_rate);
  void Reset() { past_ = {}; }
  // The louder of the two. Never less than the samples themselves.
  float Next(float left, float right);

 private:
  static constexpr size_t kStages = 8;
  // Each side goes through two rows of all-pass filters, which leave it a quarter of a
  // cycle apart. The root of the sum of their squares is the height of the wave.
  using Rows = std::array<float, 4>;

  std::array<Rows, kStages> turns_{};
  std::array<Rows, kStages + 1> past_{};  // What last went into each stage, and out of the last.
};

}  // namespace audio

#endif
