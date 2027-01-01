#ifndef DOMAINS_MEDIA_APPS_STUDIO_LIBRARY_H
#define DOMAINS_MEDIA_APPS_STUDIO_LIBRARY_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <memory>
#include <vector>

#include "domains/media/libs/engine/finder.h"

namespace studio {

// A plug-in that can't be used here.
struct Skipped {
  juce::String file;
  bool broke;  // It crashed or hung as it was opened. Or else there was nothing in it.
  bool operator==(const Skipped&) const = default;
};
struct Finds {
  juce::Array<juce::PluginDescription> plugins;  // By name.
  std::vector<Skipped> skipped;
  juce::StringArray gone;  // The folders that weren't there.
};

// How far it is, for the player.
juce::String Progress(const engine::Search& search);

// Where plug-ins are installed on this kind of computer, whether those folders are there or not.
juce::StringArray SystemFolders();

// Every plug-in in those and in `folders`. `program` as for engine::Scanner, and the rest as for
// engine::FindPlugins. Calls `on_found` with all that it has so far, each time that it has more.
using OnFound = std::function<void(const juce::Array<juce::PluginDescription>& plugins)>;
Finds Installed(
    const juce::File& program, const juce::StringArray& folders, const juce::File& remembered,
    const engine::GoOn& go_on = [](const auto&) { return true; },
    const OnFound& on_found = [](const auto&) {});

// The plug-ins on this computer, and where the player has them. It looks for them on a thread of
// its own. For the message thread.
class Library final : private juce::Timer {
 public:
  // `remembered` is for this, and `others` are the files of those that look without a screen.
  Library(juce::File program, juce::File remembered, juce::Array<juce::File> others = {});
  ~Library() override;

  // It has begun to look, or has found them all.
  std::function<void()> on_change = [] {};
  // There are other plug-ins in finds(). Before on_change, if it is both.
  std::function<void()> on_plugins = [] {};
  // How far it is has changed.
  std::function<void()> on_progress = [] {};

  // Besides the system's. Each of these looks again.
  const juce::StringArray& folders() const { return folders_; }
  void SetFolders(const juce::StringArray& folders);
  void Add(const juce::File& folder);  // Unless it is there already.
  void Remove(const juce::String& folder);

  // Only what is new or has changed is opened, and what had nothing in it.
  void Look();
  void TryAgain(const juce::String& plugin);
  void TryAllAgain();

  bool looking() const { return job_ != nullptr; }
  // While it looks, the last that it found. Or the plug-ins that it has so far, if it never got to
  // the end.
  const Finds& finds() const { return finds_; }
  bool has_looked() const { return has_looked_; }
  const engine::Search& search() const { return search_; }
  // Every kTickMs while it looks, by itself.
  void Tick();
  static constexpr int kTickMs = 50;

 private:
  class Job;

  void timerCallback() override { Tick(); }

  const juce::File program_, remembered_;
  const juce::Array<juce::File> others_;
  juce::StringArray folders_;
  Finds finds_;
  bool has_looked_ = false;
  engine::Search search_;
  std::unique_ptr<Job> job_;
};

}  // namespace studio

#endif
