#ifndef DOMAINS_MEDIA_LIBS_ENGINE_RECORDING_H
#define DOMAINS_MEDIA_LIBS_ENGINE_RECORDING_H

#include <juce_audio_basics/juce_audio_basics.h>

namespace engine {

// All of a sound file, at the rate that it is to be played at. It has one or two channels.
struct Recording {
  double rate;
  juce::AudioBuffer<float> audio;
};

// As it is held in memory, in seconds.
inline constexpr double kLongestRecording = 3600;

}  // namespace engine

#endif
