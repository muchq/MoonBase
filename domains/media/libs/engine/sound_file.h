#ifndef DOMAINS_MEDIA_LIBS_ENGINE_SOUND_FILE_H
#define DOMAINS_MEDIA_LIBS_ENGINE_SOUND_FILE_H

#include <juce_audio_formats/juce_audio_formats.h>

#include <memory>

#include "domains/media/libs/engine/recording.h"

namespace engine {

// To read a WAV or AIFF file from, or null with the reason in `error` if it is no sound that a
// song can have. By what is in it, whatever it is called.
std::unique_ptr<juce::AudioFormatReader> OpenSound(const juce::File& file, juce::String& error);

// When `sound` was last louder than `quiet`, in seconds from its start, or `from` if it isn't after
// that.
double LoudUntil(juce::AudioFormatReader& sound, double from, float quiet);

// The first two channels of a WAV or AIFF file, or nothing and why. Not for the audio thread.
std::shared_ptr<const Recording> ReadRecording(const juce::File& file, double rate,
                                               juce::String& error);

// The same, but one that is longer than `whole` seconds is in pieces, and none of them is there
// yet.
std::shared_ptr<const Recording> OpenRecording(const juce::File& file, double rate,
                                               juce::String& error, double whole = 10.0);

// The same sound at another rate. Leaves all up to nine tenths of what the lower rate can hold as
// it is, and lets nothing fold back from above that.
juce::AudioBuffer<float> Resample(const juce::AudioBuffer<float>& audio, int from, int to);

}  // namespace engine

#endif
