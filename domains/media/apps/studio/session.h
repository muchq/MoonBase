#ifndef DOMAINS_MEDIA_APPS_STUDIO_SESSION_H
#define DOMAINS_MEDIA_APPS_STUDIO_SESSION_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <optional>
#include <vector>

#include "domains/media/libs/engine/engine.h"
#include "domains/media/libs/project/project.h"

namespace studio {

// A song's folder ends in this.
inline constexpr char kExtension[] = ".mqstudio";

// The song that is open, and the engine that plays it. For the message thread.
class Session final : private juce::Timer {
 public:
  // `program` as for Engine. `untitled` is the folder that keeps a song that was never saved.
  Session(const juce::File& program, juce::File untitled, const engine::Choice& choice = {});

  // The song, or how its instrument is doing.
  std::function<void()> on_change = [] {};

  const project::Project& song() const { return song_; }
  // Where it is saved, if it ever was.
  const std::optional<juce::File>& folder() const { return folder_; }
  // The same, or where it is kept until then.
  const juce::File& place() const { return folder_ ? *folder_ : untitled_; }
  juce::String name() const;
  bool changed() const { return changed_; }  // Since it was saved.

  // Each lets go of the song that was open, and of what it had that isn't saved.
  void New();
  juce::Result Open(const juce::File& folder);     // As it was saved.
  juce::Result Recover(const juce::File& folder);  // With the work that it kept there.
  void Discard();                                  // For good, as the app closes.

  // Calls `done` once `song` has the plug-ins' latest settings. New, Open and Recover have to wait
  // for that, and for Save.
  void Fetch(std::function<void()> done);
  // `done` hears how it went.
  void Save(const juce::File& folder, std::function<void(juce::Result)> done);
  // Keeps the work that isn't saved, but never over what was kept there before it.
  void Autosave();
  // Every kTickMs, by itself: keeps what has changed, and says so if a plug-in is slow to save.
  void Tick();
  static constexpr int kTickMs = 2000;

  // Every plug-in that there is. The song's are loaded once they are among them.
  void SetInstalled(const juce::Array<juce::PluginDescription>& plugins);
  juce::Array<juce::PluginDescription> Instruments() const;
  // By its createIdentifierString, what a new song starts with if it is installed: the last that
  // the player chose.
  juce::String favourite;
  // With the sound that it had in this song, if it was there before. The one that plays goes once
  // it has handed over its own, unless there is another choice or song by then.
  void SetInstrument(const juce::PluginDescription& plugin);
  // The one that plays, or that would.
  const project::Plugin* instrument() const;

  // How the instrument is doing, in words, or nothing if all is well.
  juce::String Status() const;
  // Whether it has an editor to open.
  bool playing() const;
  // Whether it, or all of the sound, is off until TurnOn.
  bool off() const;
  void TurnOn();
  void ShowEditor() { engine_.Show(kTrack); }
  void Play(const juce::MidiMessage& message) { engine_.Play(kTrack, message); }

  engine::Engine& engine() { return engine_; }

 private:
  static constexpr int kTrack = 1;  // The engine's number for the only one so far.

  void Replace(project::Project song, std::optional<juce::File> folder, bool changed);
  void Load();  // What isn't in the engine yet.
  void StartWithOne();
  void Put(const juce::PluginDescription& plugin);
  void Switch(const juce::PluginDescription& plugin);
  void Take(int track);  // The settings that the engine has heard.
  void timerCallback() override { Tick(); }

  const juce::File untitled_;
  project::Project song_;
  std::optional<juce::File> folder_;
  bool changed_ = false;
  bool kept_ = true;                     // Or it has changed since the last autosave too.
  bool ours_ = false;                    // What is kept, if anything.
  std::vector<project::Plugin> others_;  // That were chosen in this song before.
  int choices_ = 0;                      // Of an instrument or a song, so far.
  int fetches_ = 0;
  bool slow_ = false;     // As one of them is.
  juce::String trouble_;  // Why it can't be.
  bool looked_ = false;   // For the plug-ins.
  juce::KnownPluginList installed_;
  engine::Engine engine_;
};

}  // namespace studio

#endif
