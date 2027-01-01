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

// Where plug-ins are installed on this kind of computer, whether those folders are there or not.
juce::StringArray SystemFolders();

// Every plug-in in those and in `folders`. `program` as for engine::Scanner, and the rest as for
// engine::FindPlugins.
Finds Installed(
    const juce::File& program, const juce::StringArray& folders, const juce::File& remembered,
    const engine::GoOn& go_on = [](const auto&) { return true; });

// The plug-ins on this computer, and where the player has them. It looks for them on a thread of
// its own. For the message thread.
class Library final : private juce::Timer {
 public:
  // `remembered` is for this, and `others` are the files of those that look without a screen.
  Library(juce::File program, juce::File remembered, juce::Array<juce::File> others = {});
  ~Library() override;

  // It has begun to look, or has found them all.
  std::function<void()> on_change = [] {};

  // Besides the system's. Each of these looks again.
  const juce::StringArray& folders() const { return folders_; }
  void SetFolders(const juce::StringArray& folders);
  void Add(const juce::File& folder);  // Unless it is there already.
  void Remove(const juce::String& folder);

  // Only what is new or has changed is opened, and what had nothing in it.
  void Look();
  void TryAgain(const juce::String& plugin);
  void TryAllAgain();

  // Whether it is at it, and until then the last that it found.
  bool looking() const { return job_ != nullptr; }
  const Finds& finds() const { return finds_; }
  // The path of what it looks at.
  juce::String doing() const;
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
  std::unique_ptr<Job> job_;
};

}  // namespace studio

#endif
