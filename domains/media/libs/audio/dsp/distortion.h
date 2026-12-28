#ifndef DOMAINS_MEDIA_LIBS_AUDIO_DSP_DISTORTION_H
#define DOMAINS_MEDIA_LIBS_AUDIO_DSP_DISTORTION_H

#include "domains/media/libs/audio/dsp/poles.h"

namespace audio {

// tanh, without most of what a plain one folds back from past the top of the range. It
// takes the mean of the curve between each sample and the last, and so is half a
// sample late and a little dull at the very top.
class Saturator {
 public:
  float Next(float in);

 private:
  double in_ = 0.0;
  double area_ = 0.0;  // Under the curve, up to that.
};

struct DistortionSettings {
  float amount = 0.0f;       // 0..1, and at 0 the sound is left as it came.
  float tone_hz = 20000.0f;  // What it makes above this is taken away.

  bool operator==(const DistortionSettings&) const = default;
};

// Hard distortion that favours the highs, so that it tears rather than booms.
class Distortion {
 public:
  void Reset() { *this = {}; }
  float Process(float in, const DistortionSettings& settings, float sample_rate);

 private:
  Poles split_;
  Poles tone_;
  Saturator saturator_;
};

}  // namespace audio

#endif
