#ifndef DOMAINS_MEDIA_LIBS_ENGINE_SOUND_FILE_H
#define DOMAINS_MEDIA_LIBS_ENGINE_SOUND_FILE_H

#include <juce_audio_basics/juce_audio_basics.h>

#include <memory>

#include "domains/media/libs/engine/recording.h"

namespace engine {

// The first two channels of a WAV or AIFF file, or nothing and why. Not for the audio thread.
std::shared_ptr<const Recording> ReadRecording(const juce::File& file, double rate,
                                               juce::String& error);

// The same sound at another rate. Leaves all up to nine tenths of what the lower rate can hold as
// it is, and lets nothing fold back from above that.
juce::AudioBuffer<float> Resample(const juce::AudioBuffer<float>& audio, int from, int to);

}  // namespace engine

#endif
