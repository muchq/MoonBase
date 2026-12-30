#ifndef DOMAINS_MEDIA_APPS_STUDIO_SESSION_H
#define DOMAINS_MEDIA_APPS_STUDIO_SESSION_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <future>
#include <optional>
#include <utility>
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
  // Keeps the work that isn't saved, but never over what was kept there before it. On a thread of
  // its own, as a sampler's settings can take seconds.
  void Autosave();
  // Waits for that, if it is still at it.
  void Settle();
  // Every kTickMs, by itself: keeps what has changed, and says so if a plug-in is slow to save.
  void Tick();
  static constexpr int kTickMs = 2000;

  // Makes `change` to the song, which Undo takes back. `what` is said after "Undo". Plug-ins that
  // go hand over their settings first, and until then other changes wait too. One that would make a
  // song that couldn't be saved does nothing. A plug-in that stays keeps its settings, whatever
  // `change` does, and one that was on its track before has its last ones back.
  void Edit(const juce::String& what, std::function<void(project::Project&)> change);
  // For a new track. No track in this song has ever had it.
  int NewId() { return ++last_id_; }
  // Neither turns a plug-in's knobs back, or does anything if there is nothing to do.
  void Undo();
  void Redo();
  // What each would take back or do again, or nothing.
  juce::String undoes() const { return undo_.empty() ? juce::String() : undo_.back().what; }
  juce::String redoes() const { return redo_.empty() ? juce::String() : redo_.back().what; }
  static constexpr size_t kMostSteps = 200;

  // Every plug-in that there is. The song's are loaded once they are among them.
  void SetInstalled(const juce::Array<juce::PluginDescription>& plugins);
  juce::Array<juce::PluginDescription> Instruments() const;
  // By its createIdentifierString, what a new song starts with if it is installed: the last that
  // the player chose.
  juce::String favourite;
  // An edit. If the player chooses again while the last choice still waits, only this one counts.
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
  void ShowEditor() { engine_.Show(track()); }
  void Play(const juce::MidiMessage& message) { engine_.Play(track(), message); }

  engine::Engine& engine() { return engine_; }

 private:
  struct Step {
    juce::String what;
    project::Project song;  // On the other side of it, without the plug-ins' settings.
  };

  // The one that the window shows, or 0.
  int track() const { return song_.tracks.empty() ? 0 : song_.tracks[0].id; }
  void Replace(project::Project song, std::optional<juce::File> folder, bool changed);
  void Load();  // What isn't in the engine yet.
  void StartWithOne();
  void Put(const juce::PluginDescription& plugin, project::Project& song);

  void Do(std::function<void()> change);  // Once those before it are done.
  void Change(const juce::String& what, const std::function<void(project::Project&)>& change);
  void Move(std::vector<Step>& from, std::vector<Step>& to);
  // Calls `apply` once every plug-in that isn't in `next` has handed over its settings.
  void Leave(const project::Project& next, std::function<void()> apply);
  void Become(project::Project next);
  void CarrySettings(project::Project& next) const;
  void Tell(const project::Project& last);  // Tells the engine what has changed since.
  void Kept(const juce::Result& how);
  void Take(int track);  // The settings that the engine has heard.
  void timerCallback() override { Tick(); }

  const juce::File untitled_;
  project::Project song_;
  std::optional<juce::File> folder_;
  bool changed_ = false;
  bool kept_ = true;               // Or being kept. If not, it has changed since.
  bool ours_ = false;              // What is kept, if anything.
  std::vector<Step> undo_, redo_;  // The next is last.
  int last_id_ = 0;
  // The last settings of each plug-in that has gone from a track, in case it comes back.
  std::vector<std::pair<int, project::Plugin>> gone_;
  bool waits_ = false;                       // A change does, for a plug-in to hand over.
  std::function<void()> leaving_;            // That one, unless it came to nothing.
  bool choosing_ = false;                    // It is of an instrument.
  std::vector<std::function<void()>> next_;  // The changes after it.
  std::future<juce::Result> keeping_;        // The autosave that is under way.
  engine::Timeline timeline_;                // As the engine has it.
  int fetches_ = 0;
  bool slow_ = false;     // As one of them is.
  juce::String trouble_;  // Why it can't be.
  bool looked_ = false;   // For the plug-ins.
  juce::KnownPluginList installed_;
  engine::Engine engine_;
};

}  // namespace studio

#endif
