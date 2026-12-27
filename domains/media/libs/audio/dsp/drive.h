#ifndef DOMAINS_MEDIA_LIBS_AUDIO_DSP_DRIVE_H
#define DOMAINS_MEDIA_LIBS_AUDIO_DSP_DRIVE_H

#include <array>

namespace audio {

// Soft clipping, always within +/- 1. Pushed hard, it flattens a lopsided wave to
// one side, so it takes away the offset that the pushing adds.
// It does not oversample, so high notes alias when pushed.
class Drive {
 public:
  void Reset() { lean_ = 0.0f; }
  // At a `gain` of 1 it is a plain tanh.
  float Next(float in, float gain, float sample_rate);

 private:
  float lean_ = 0.0f;
};

// The same for two signals that go to different places in the stereo picture. It
// turns both down alike, so driving them doesn't move either.
class DrivePair {
 public:
  void Reset() { leans_ = {}; }
  // `together` is how much the two add up: at 1 they are heard as one signal, whose
  // sum comes out as Drive would make it, and at 0 on opposite sides.
  std::array<float, 2> Next(std::array<float, 2> in, float together, float gain, float sample_rate);

 private:
  std::array<float, 2> leans_{};
};

}  // namespace audio

#endif
