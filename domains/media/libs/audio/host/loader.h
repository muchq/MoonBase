#ifndef DOMAINS_MEDIA_LIBS_AUDIO_HOST_LOADER_H
#define DOMAINS_MEDIA_LIBS_AUDIO_HOST_LOADER_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

namespace audio::host {

// Loads a plug-in ready to play, so that its first notes don't allocate. Null, with `error`
// saying why, if it can't. For the message thread.
std::unique_ptr<juce::AudioPluginInstance> Load(juce::AudioPluginFormat& format,
                                                const juce::PluginDescription& plugin, double rate,
                                                int block, juce::String& error);

}  // namespace audio::host

#endif
