#ifndef DOMAINS_MEDIA_LIBS_AUDIO_DSP_NOISE_H
#define DOMAINS_MEDIA_LIBS_AUDIO_DSP_NOISE_H

#include <cstdint>

namespace audio {

// Numbers at random, in the same order each time. Another seed gives another order.
class Random {
 public:
  Random() = default;
  explicit Random(std::uint32_t seed) : state_(seed) {}

  float Share();   // 0..1
  float Signed();  // -1..1

 private:
  std::uint32_t state_ = 1;
};

// White noise, as loud as a saw. What a filter leaves of it is as loud at any sample rate.
float White(Random& random, float sample_rate);

}  // namespace audio

#endif
