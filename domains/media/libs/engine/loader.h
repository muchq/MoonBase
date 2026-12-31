#ifndef DOMAINS_MEDIA_LIBS_ENGINE_LOADER_H
#define DOMAINS_MEDIA_LIBS_ENGINE_LOADER_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

namespace engine {

// Offline, a plug-in may take longer over a block than it lasts, to sound better or to wait for
// what it reads from a disk.
enum class Pace { kLive, kOffline };

// Loads a plug-in ready to play, so that its first notes don't allocate. Null, with `error`
// saying why, if it can't. For the message thread.
std::unique_ptr<juce::AudioPluginInstance> Load(juce::AudioPluginFormat& format,
                                                const juce::PluginDescription& plugin, double rate,
                                                int block, juce::String& error,
                                                Pace pace = Pace::kLive);

// The same, from whichever of `formats` it is for, and with `settings` unless they are empty.
std::unique_ptr<juce::AudioPluginInstance> Load(const juce::AudioPluginFormatManager& formats,
                                                const juce::PluginDescription& plugin,
                                                const juce::MemoryBlock& settings, double rate,
                                                int block, juce::String& error,
                                                Pace pace = Pace::kLive);

// Its second input, which hears what may be anything else. It is off until this turns it on, and
// without it a plug-in that wants one hears itself.
bool HasSidechain(const juce::AudioProcessor& plugin);
// Gets it ready again if that changes anything, so nothing may be playing it.
void SetSidechain(juce::AudioProcessor& plugin, bool on, double rate, int block);

// Gets one ready again, for another rate or a longer block.
void Prepare(juce::AudioProcessor& plugin, double rate, int block);

}  // namespace engine

#endif
