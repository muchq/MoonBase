#ifndef DOMAINS_MEDIA_LIBS_ENGINE_RECORDING_H
#define DOMAINS_MEDIA_LIBS_ENGINE_RECORDING_H

#include <juce_audio_basics/juce_audio_basics.h>

namespace engine {

// All of a sound file, at the rate that it is to be played at. It has one or two channels.
struct Recording {
  double rate;
  juce::AudioBuffer<float> audio;
  // For one that goes round and was made at another rate, whose ends would hear silence past them:
  // how long a round is, and the same number of samples from before its end and from its start, as
  // each hears the other. With none, `audio` will do.
  int round = 0;
  juce::AudioBuffer<float> seam = {};
};

// As it is held in memory, in seconds.
inline constexpr double kLongestRecording = 3600;

}  // namespace engine

#endif
