#ifndef DOMAINS_MEDIA_LIBS_ENGINE_FINDER_H
#define DOMAINS_MEDIA_LIBS_ENGINE_FINDER_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>

namespace engine {

// How far it is.
struct Search {
  juce::StringArray at;   // The folder that it looks in, or the plug-ins that are open, by path.
  int done = 0, all = 0;  // Of those to open, once it knows them.
  bool operator==(const Search&) const = default;
};
// Called before each folder, and every kPollMs or so while plug-ins are open. False stops it.
using GoOn = std::function<bool(const Search&)>;
inline constexpr int kPollMs = 50;

// Makes `list` the plug-ins in `folders`, each of them once. Only those that are new or have
// changed since the last time are opened, by `scanner`, and any that had nothing in them, which
// this returns. `remembered` is the file that knows the others, and the ones to skip. Give each
// format its own. If it was stopped, `list` has only some of them, and the next time goes on.
//
// Several are open at once, each on a thread of its own. One that breaks then is opened once more,
// alone, before it is one to skip: it may be another that it couldn't be open with. `list` and
// `remembered` have each as soon as it is found, and only change between calls of `go_on`.
juce::StringArray FindPlugins(
    juce::KnownPluginList& list, juce::KnownPluginList::CustomScanner& scanner,
    juce::AudioPluginFormat& format, const juce::FileSearchPath& folders,
    const juce::File& remembered, const GoOn& go_on = [](const auto&) { return true; });

// Has the next time open this one again, even if it is one to skip.
void Forget(const juce::File& remembered, const juce::String& plugin);

}  // namespace engine

#endif
