#ifndef DOMAINS_MEDIA_LIBS_ENGINE_DELAY_H
#define DOMAINS_MEDIA_LIBS_ENGINE_DELAY_H

#include <juce_audio_basics/juce_audio_basics.h>

#include <algorithm>
#include <cstdint>

namespace engine {

// Makes sound on two channels later. How much later can change while it plays, without a click.
class Delay {
 public:
  // In samples: the most that it can be, and how long a change takes once there is enough of the
  // sound to make it.
  Delay(int most, int fade)
      : most_(most), fade_(static_cast<float>(fade)), last_(2, juce::nextPowerOfTwo(most + 1)) {
    last_.clear();  // So that the audio thread is the first to touch none of it.
  }

  // `out` may be `in`. `at_once` begins afresh, after silence.
  void Play(const float* const* in, float* const* out, int samples, int wanted, bool at_once) {
    wanted = std::min(wanted, most_);
    if (at_once) {
      now_ = next_ = wanted;
      written_ = 0;
    }
    if (now_ == 0 && next_ == 0 && wanted == 0) {
      written_ = 0;
      for (int c = 0; c < 2; ++c)
        if (in[c] != out[c]) juce::FloatVectorOperations::copy(out[c], in[c], samples);
      return;
    }
    const auto mask = static_cast<std::int64_t>(last_.getNumSamples()) - 1;
    for (int i = 0; i < samples; ++i, ++written_) {
      if (next_ == now_ && wanted != now_ && written_ >= wanted) {
        next_ = wanted;
        faded_ = 0;
      }
      const float part = next_ == now_ ? 0.0f : static_cast<float>(++faded_) / fade_;
      for (int c = 0; c < 2; ++c) {
        float* const last = last_.getWritePointer(c);
        last[written_ & mask] = in[c][i];
        const auto at = [&](int delay) {
          return delay > written_ ? 0.0f : last[(written_ - delay) & mask];
        };
        out[c][i] = part == 0.0f ? at(now_) : at(now_) * (1.0f - part) + at(next_) * part;
      }
      if (next_ != now_ && static_cast<float>(faded_) >= fade_) now_ = next_;
    }
  }
  // Whether it has got there.
  bool Is(int wanted) const { return now_ == next_ && now_ == std::min(wanted, most_); }

 private:
  const int most_;
  const float fade_;
  juce::AudioBuffer<float> last_;
  std::int64_t written_ = 0;  // Since it was last at rest.
  int now_ = 0, next_ = 0, faded_ = 0;
};

}  // namespace engine

#endif
