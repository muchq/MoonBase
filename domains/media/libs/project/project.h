#ifndef DOMAINS_MEDIA_LIBS_PROJECT_PROJECT_H
#define DOMAINS_MEDIA_LIBS_PROJECT_PROJECT_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <optional>
#include <vector>

namespace project {

// A plug-in as a project knows it: what identifies it on any computer, never where it is, and
// its settings. Holding one doesn't need the plug-in to be here.
struct Plugin {
  juce::String format, name, manufacturer;
  int id = 0;
  juce::MemoryBlock settings;

  bool operator==(const Plugin&) const = default;
};

struct Track {
  juce::String name;
  std::optional<Plugin> instrument;

  bool operator==(const Track&) const = default;
};

struct Project {
  std::vector<Track> tracks;

  bool operator==(const Project&) const = default;
};

Plugin Describe(const juce::PluginDescription& plugin);

// The plug-in to load for `plugin`, if it is installed and it's clear which one it is.
std::optional<juce::PluginDescription> Find(const Plugin& plugin,
                                            const juce::KnownPluginList& installed);

// The names of the plug-ins that aren't, once each.
juce::StringArray Missing(const Project& project, const juce::KnownPluginList& installed);

// A project is a folder. A save that fails leaves the last one as it was.
juce::Result Save(const Project& project, const juce::File& folder);
// `project` is changed only if this works.
juce::Result Open(const juce::File& folder, Project& project);

// Work that isn't saved yet goes beside the project, and stays until the next Save or Drop.
juce::Result Autosave(const Project& project, const juce::File& folder);
bool HasAutosave(const juce::File& folder);
juce::Result OpenAutosave(const juce::File& folder, Project& project);
void DropAutosave(const juce::File& folder);

}  // namespace project

#endif
