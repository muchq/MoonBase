#ifndef DOMAINS_MEDIA_LIBS_ENGINE_FINDER_H
#define DOMAINS_MEDIA_LIBS_ENGINE_FINDER_H

#include <juce_audio_processors/juce_audio_processors.h>

namespace engine {

// Makes `list` the plug-ins in `folders`. Only those that are new or have changed since the last
// time are opened, by the list's scanner, and any that had nothing in them. `remembered` is the
// file that knows the others, and the ones to skip. Give each format its own.
void FindPlugins(juce::KnownPluginList& list, juce::AudioPluginFormat& format,
                 const juce::FileSearchPath& folders, const juce::File& remembered);

}  // namespace engine

#endif
