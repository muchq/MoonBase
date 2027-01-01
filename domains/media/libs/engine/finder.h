#ifndef DOMAINS_MEDIA_LIBS_ENGINE_FINDER_H
#define DOMAINS_MEDIA_LIBS_ENGINE_FINDER_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>

namespace engine {

// Called before each folder and each plug-in that it looks at, with its path. False stops it.
using GoOn = std::function<bool(const juce::String& path)>;

// Makes `list` the plug-ins in `folders`, each of them once. Only those that are new or have
// changed since the last time are opened, by the list's scanner, and any that had nothing in them,
// which this returns. `remembered` is the file that knows the others, and the ones to skip. Give
// each format its own. If it was stopped, `list` has only some of them, and the next time goes on.
juce::StringArray FindPlugins(
    juce::KnownPluginList& list, juce::AudioPluginFormat& format,
    const juce::FileSearchPath& folders, const juce::File& remembered,
    const GoOn& go_on = [](const auto&) { return true; });

// Has the next time open this one again, even if it is one to skip.
void Forget(const juce::File& remembered, const juce::String& plugin);

}  // namespace engine

#endif
