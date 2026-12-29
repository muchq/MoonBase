#ifndef DOMAINS_MEDIA_LIBS_AUDIO_DSP_MOST_H
#define DOMAINS_MEDIA_LIBS_AUDIO_DSP_MOST_H

#include <atomic>

namespace audio {

// The most of a level since it was last looked at, from the audio thread to a meter. One
// thread adds and another takes, and neither waits.
class Most {
 public:
  void Add(float value) {
    if (value > most_.load(std::memory_order_relaxed))
      most_.store(value, std::memory_order_relaxed);
  }
  float Take() { return most_.exchange(0.0f); }

 private:
  std::atomic<float> most_{0.0f};
};

}  // namespace audio

#endif
