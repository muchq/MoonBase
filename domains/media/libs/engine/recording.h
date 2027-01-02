#ifndef DOMAINS_MEDIA_LIBS_ENGINE_RECORDING_H
#define DOMAINS_MEDIA_LIBS_ENGINE_RECORDING_H

#include <juce_audio_basics/juce_audio_basics.h>

#include <cstdint>
#include <memory>

#include "domains/media/libs/engine/long_sound.h"

namespace engine {

// A sound file, at the rate that it is to be played at. It has one or two channels.
struct Recording {
  double rate;
  juce::AudioBuffer<float> audio;  // All of it, unless it is too long.
  // For one that goes round and was made at another rate, whose ends would hear silence past them:
  // how long a round is, and the same number of samples from before its end and from its start, as
  // each hears the other. With none, `audio` will do.
  std::int64_t round = 0;
  juce::AudioBuffer<float> seam = {};
  std::shared_ptr<LongSound> pieces = {};  // Then it is here.

  std::int64_t samples() const { return pieces ? pieces->samples() : audio.getNumSamples(); }
};

// In seconds. So that a file that is broken can't ask for endless memory.
inline constexpr double kLongestRecording = 24 * 60 * 60;

}  // namespace engine

#endif
