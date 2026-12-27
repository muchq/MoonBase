#ifndef DOMAINS_MEDIA_LIBS_AUDIO_DSP_DRIVE_H
#define DOMAINS_MEDIA_LIBS_AUDIO_DSP_DRIVE_H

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

}  // namespace audio

#endif
