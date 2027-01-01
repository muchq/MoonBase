#ifndef DOMAINS_MEDIA_LIBS_ENGINE_LOADER_H
#define DOMAINS_MEDIA_LIBS_ENGINE_LOADER_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>
#include <vector>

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

// Its second input, which hears what may be anything else. Without it a plug-in that wants one
// hears itself. Some have it on as they load.
bool HasSidechain(const juce::AudioProcessor& plugin);
// Gets it ready again if that changes anything, so nothing may be playing it.
void SetSidechain(juce::AudioProcessor& plugin, bool on, double rate, int block);

// Has all of its outputs on, or only those that are at first. A plug-in may leave off those that
// move others, or those of each drum, until someone wants them. SetOutputs does what the plug-in
// lets it, as SetSidechain does, and HasOutputsToSet says whether there is anything to do.
bool HasOutputsToSet(const juce::AudioProcessor& plugin, bool all);
void SetOutputs(juce::AudioProcessor& plugin, bool all, double rate, int block);

// Those of its parameters that a curve can move. The others can be thousands that no one is meant
// to see, as JUCE makes one of each MIDI controller.
std::vector<juce::HostedAudioProcessorParameter*> Automatable(const juce::AudioProcessor& plugin);

// Gets one ready again, for another rate or a longer block.
void Prepare(juce::AudioProcessor& plugin, double rate, int block);

}  // namespace engine

#endif
