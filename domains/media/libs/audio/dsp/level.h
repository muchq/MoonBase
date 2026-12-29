#ifndef DOMAINS_MEDIA_LIBS_AUDIO_DSP_LEVEL_H
#define DOMAINS_MEDIA_LIBS_AUDIO_DSP_LEVEL_H

#include <algorithm>
#include <cmath>

namespace audio {

// What an effect makes of a sample it is given. 80 dB over is a fault, not a sound.
inline float Clean(float in) {
  constexpr float kLargest = 1e4f;
  return std::isfinite(in) ? std::clamp(in, -kLargest, kLargest) : 0.0f;
}

inline float Gain(float db) { return std::pow(10.0f, db / 20.0f); }

}  // namespace audio

#endif
