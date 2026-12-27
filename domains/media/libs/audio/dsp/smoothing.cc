#include "domains/media/libs/audio/dsp/smoothing.h"

#include <cmath>

namespace audio {

float Approach(float seconds, float remaining, float sample_rate) {
  const float samples = seconds * sample_rate;
  return samples < 1.0f ? 1.0f : 1.0f - std::exp(std::log(remaining) / samples);
}

}  // namespace audio
