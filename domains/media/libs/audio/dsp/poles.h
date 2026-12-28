#ifndef DOMAINS_MEDIA_LIBS_AUDIO_DSP_POLES_H
#define DOMAINS_MEDIA_LIBS_AUDIO_DSP_POLES_H

#include <algorithm>
#include <cmath>
#include <numbers>

namespace audio {

// Two poles of a state-variable filter, solved with no delay in its feedback.
class Poles {
 public:
  struct Parts {
    float low, band, high;
  };
  // What Next takes for a cutoff, which it keeps in range.
  static float Pitch(float hz, float sample_rate) {
    return std::tan(std::numbers::pi_v<float> * std::clamp(hz / sample_rate, 0.0001f, 0.45f));
  }
  // `damping` is one over the resonance's Q: 2 is no peak, 0 would ring forever.
  Parts Next(float in, float pitch, float damping) {
    const float high = (in - (pitch + damping) * band_ - low_) / (1.0f + pitch * (pitch + damping));
    const float band = pitch * high + band_;
    const float low = pitch * band + low_;
    band_ = pitch * high + band;
    low_ = pitch * band + low;
    return {low, band, high};
  }

 private:
  float band_ = 0.0f;
  float low_ = 0.0f;
};

}  // namespace audio

#endif
