#ifndef DOMAINS_MEDIA_LIBS_AUDIO_DSP_FILTER_H
#define DOMAINS_MEDIA_LIBS_AUDIO_DSP_FILTER_H

namespace audio {

// Two-pole state-variable low-pass.
class LowPass {
 public:
  void Reset();
  float Process(float in, float cutoff_hz, float resonance, float sample_rate);

  // The gain Process applies to a sine at `hz`, for drawing the curve.
  static float Magnitude(float hz, float cutoff_hz, float resonance);

 private:
  float band_ = 0.0f;
  float low_ = 0.0f;
};

}  // namespace audio

#endif
