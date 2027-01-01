#ifndef DOMAINS_MEDIA_APPS_STUDIO_SESSION_H
#define DOMAINS_MEDIA_APPS_STUDIO_SESSION_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <future>
#include <map>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "domains/media/libs/engine/chain.h"
#include "domains/media/libs/engine/engine.h"
#include "domains/media/libs/engine/mix.h"
#include "domains/media/libs/engine/sound.h"
#include "domains/media/libs/project/project.h"

namespace studio {

// A song's folder ends in this.
inline constexpr char kExtension[] = ".mqstudio";
// What all of the tracks together go to is called.
inline constexpr char kMain[] = "Main";

// What is to be audio, with its instrument and effects in it. What comes after those, the volume,
// pan and sends, stays as it is beside it.
struct Bounce {
  int track = 0;
  // Only this of it, which goes to a new track.
  std::optional<project::Place> clip = {};
  // Or the track plays that from now on. Otherwise a new one does, and it is muted.
  bool in_place = false;
};

// The song that is open, and the engine that plays it. For the message thread.
class Session final : private juce::Timer {
 public:
  // `program` as for Engine. `untitled` is the folder that keeps a song that was never saved.
  Session(const juce::File& program, juce::File untitled, const engine::Choice& choice = {});

  // The song, or how its instrument is doing.
  std::function<void()> on_change = [] {};
  // Before the song that is open is let go of.
  std::function<void()> on_leave = [] {};
  // The player has taken hold of a knob in the window of a plug-in, which a curve could move.
  std::function<void(int plugin, const std::string& parameter)> on_touched =
      [](int, const std::string&) {};

  // The player wants one.
  std::function<void(const Bounce&)> on_bounce = [](const Bounce&) {};

  // Ends the recording that is under way, if any, and puts all of it in the song.
  std::function<void()> on_end_take = [] {};

  const project::Project& song() const { return song_; }
  // How many there have been, as another can have tracks and clips with the same IDs.
  int songs() const { return songs_; }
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
  // What does it there. A test can hold it up.
  std::function<juce::Result(const project::Project&, const juce::File&)> keep = project::Autosave;
  // Waits for that, if it is still at it.
  void Settle();
  // Every kTickMs, by itself: keeps what has changed, and says so if a plug-in is slow to save.
  void Tick();
  static constexpr int kTickMs = 2000;

  // Makes `change` to the song, which Undo takes back. `what` is said after "Undo". Plug-ins that
  // go hand over their settings first, and until then other changes wait too. One that would make a
  // song that couldn't be saved does nothing, and Status says why until the next. After a wait,
  // `change` is made again to the song as it is by then. A plug-in that stays keeps its settings,
  // whatever `change` does, and one that was on its track before has its last ones back.
  // Those that share a `group` other than 0 are one step to Undo, unless something came between.
  void Edit(const juce::String& what, std::function<void(project::Project&)> change, int group = 0);
  // One that nothing else has.
  int NewGroup() { return ++groups_; }
  // One that goes on even if the knobs of plug-ins are turned meanwhile, until there is another.
  int NewTake() { return take_ = NewGroup(); }
  // For a new track or clip. None in this song has ever had it.
  int NewId() { return ++last_id_; }
  // What the player did in a plug-in's window is a step too, and no other turns its knobs back.
  // Neither does anything if there is nothing to do.
  void Undo();
  void Redo();
  // What each would take back or do again, or nothing.
  juce::String undoes() const { return waits_ || undo_.empty() ? "" : undo_.back().what; }
  juce::String redoes() const { return waits_ || redo_.empty() ? "" : redo_.back().what; }
  static constexpr size_t kMostSteps = 200;
  // How large the settings may be that the steps have between them, in bytes. Beyond that the
  // oldest turns of knobs are no longer among the steps. The last one always is.
  size_t most_settings = size_t{128} << 20;
  // Whether a change waits for a plug-in, so that there is no telling yet what Undo would take
  // back.
  bool waits() const { return waits_; }
  // How many plug-ins that have gone could still come back with their sound.
  size_t remembered() const { return gone_.size(); }

  // The track that the keyboards play, and that everything below is about, or 0 if there is none. A
  // track that has just come is it.
  int track() const { return track_; }
  // The one that was chosen last: that, or kMix for the main track, which the keyboards can't play.
  int shown() const { return main_ ? engine::kMix : track_; }
  // If there is such a track. It isn't an edit.
  void Select(int track);
  void Refuse(const juce::String& why);  // As the alert, until something else is done.
  // Without an instrument, which the player chooses. Each is an edit.
  void AddTrack();
  // For sound files, so it never has an instrument.
  void AddAudioTrack();
  // Copies of these, from here on. On an audio track they come one after another, and otherwise
  // each gets a track of its own. Alert says why if there is one that it can't add.
  void AddSounds(const std::vector<juce::File>& files, int track, engine::Tick at);
  // Whether it has anything that could be audio.
  bool CanBounce(int track) const;
  // An edit, once the sound file with this name is in place().
  void SetBounced(const Bounce& bounce, const juce::String& file);
  void DeleteTrack();
  // An edit, unless nothing is left of the name without the spaces around it.
  void Rename(int track, const juce::String& name);
  // A bus is a track without an instrument, which has what others send it. The new one has all of
  // the chosen track, and goes where that went, or with kSend some of it, unless that is kNone.
  enum class Feed { kNone, kOut, kSend };
  void AddBus(Feed feed = Feed::kNone);
  // Those that a track could go to without hearing itself, by ID.
  std::vector<int> BusesFor(int track) const;
  // Where `track` goes: one of those, or 0 for the mix. Whatever it sent there it no longer does,
  // as all of it goes there. An edit, as are the next two.
  void SetOut(int track, int bus);
  // What it sends to another, in decibels, or nothing.
  void SetSend(int track, int bus, std::optional<double> level);
  // The track that an effect's sidechain has the sound of, or 0 for none.
  void SetHears(int effect, int track);
  // Those that it could be, whichever effect on that track, or on kMix, it is for.
  std::vector<int> HeardFrom(int track) const;
  static constexpr double kFirstSend = -12.0;
  // Whether the chosen track moves others instead of being heard, for which it lets go of where it
  // goes. Both are edits.
  void SetMover(bool mover);
  // Whether it plays the notes of `track` too, and what is played by hand there.
  void Follow(int track, bool on);

  // Heard at once in place of what the song says, whatever changes in that, until StopTrying
  // or the track goes. An Edit makes it part of the song.
  void TryMix(int track, const engine::Mix& mix);
  // The same for what it sends to a bus that it could go to, whether it does yet or not.
  void TrySend(int track, int bus, double level);
  void StopTrying();
  // While any track is soloed, only the sound that goes through one of those can be heard. It isn't
  // part of the song.
  void Solo(int track, bool on);
  bool soloed(int track) const { return soloed_.contains(track); }
  // Whether neither it nor every way from it to the mix is muted, or silenced by another that is
  // soloed.
  bool heard(int track) const;

  // Clicks on every beat while the song plays. It isn't part of the song.
  void SetMetronome(bool on);
  bool metronome() const { return timeline_.metronome; }

  // Every plug-in that there is, or those that are known so far if `scanning`. The song's are
  // loaded once they are among them, and one that is loaded stays if it no longer is.
  void SetInstalled(const juce::Array<juce::PluginDescription>& plugins, bool scanning = false);
  // Whether there may be others than those that it has.
  bool scanning() const { return !looked_; }
  juce::Array<juce::PluginDescription> Instruments() const;
  juce::Array<juce::PluginDescription> Effects() const;
  // All that aren't instruments, which a track that moves others can have too.
  juce::Array<juce::PluginDescription> Others() const;
  // By its createIdentifierString, the last that the player chose for a track that is heard. Of two
  // copies that a song could have, it is the one to load.
  juce::String favourite;
  // Of these, the plug-ins that are in none of the three above. A song that has one still plays it.
  juce::StringArray hidden;
  void Hide(const juce::PluginDescription& plugin, bool hide);
  // Why there is no instrument to choose, if there is none.
  juce::String NoInstruments() const;
  juce::String NoEffects() const;
  // An edit, unless it is of another copy of the one that is there. If the player chooses again
  // while the last choice still waits, only this one counts.
  void SetInstrument(const juce::PluginDescription& plugin);
  // Whether the chosen track is one that has none, a bus or of audio.
  bool no_instrument() const {
    const auto* const track = project::Find(song_, track_);
    return track != nullptr && (track->bus || track->audio);
  }
  // The one that plays, or that would.
  const project::Plugin* instrument() const;

  // On a track, or on all of them together for engine::kMix, the last that the sound goes through.
  // Each of these is an edit, and does nothing if there is no such track or effect.
  void AddEffect(int track, const juce::PluginDescription& plugin);
  void RemoveEffect(int effect);
  // Past as many of those with it, later or earlier, as there are.
  void MoveEffect(int effect, int by);
  // If it isn't on it is bypassed, so the sound goes past it.
  void TurnEffect(int effect, bool on);

  // What is wrong with all of Studio, whatever is chosen, in words, or nothing.
  juce::String Alert() const;
  // How what is chosen is doing, and the effects that it goes through, in words, or nothing if all
  // is well.
  juce::String Status() const;
  // What is wrong with a plug-in, by the ID that project::ForEachPlugin has for it, or nothing.
  juce::String TroubleWith(int plugin) const;
  // Whether it, or a plug-in as above, has an editor to open.
  bool playing() const { return playing(track()); }
  bool playing(int plugin) const;
  // Whether it, an effect that it goes through, or all of the sound, is off until TurnOn. An effect
  // that crashed silences what it is on.
  bool off() const;
  void TurnOn();
  void ShowEditor() { engine_.Show(track()); }
  void ShowEditor(int effect) { engine_.Show(effect); }
  // On the chosen track. A key ends on the one that it began on.
  void Play(const juce::MidiMessage& message);

  engine::Engine& engine() { return engine_; }
  const engine::Engine& engine() const { return engine_; }

 private:
  struct Sound {
    int plugin;
    project::Settings settings;
  };
  struct Step {
    juce::String what;
    int group;
    // On the other side of it, either the song, without the plug-ins' settings, or those of one.
    project::Project song = {};
    std::optional<Sound> sound = {};
  };

  void Replace(project::Project song, std::optional<juce::File> folder, bool changed);
  void AddTrackWith(const std::optional<project::Plugin>& instrument);
  void Load();  // What isn't in the engine yet.

  struct Next {
    std::function<void()> change;
    std::optional<int> choice = {};  // The track that it chooses an instrument for.
  };
  void Do(Next next);  // Once those before it are done.
  void Choose(int track, const juce::PluginDescription& plugin);
  // The one to load for `plugin`: the copy that the player chose last, if there are more.
  std::optional<juce::PluginDescription> Which(const project::Plugin& plugin) const;
  // That one, if the engine has another copy, from when not all had been found.
  std::optional<juce::PluginDescription> Instead(int id) const;
  void Change(const juce::String& what, const std::function<void(project::Project&)>& change,
              int group = 0);
  void Move(std::vector<Step>& from, std::vector<Step>& to);
  void TurnBack(std::vector<Step>& from, std::vector<Step>& to);
  // The player has turned a plug-in's knobs, which had `before`. Whether that is a new step.
  bool Turned(int plugin, const project::Settings& before, int turn);
  void LimitSteps();
  void Forget();  // The sounds that no step can bring back.
  std::set<int> Leaving(const project::Project& next) const;  // The plug-ins that go.
  // Calls `apply` once `plugins` have handed over their settings.
  void Wait(const std::set<int>& plugins, std::function<void()> apply);
  void StopWaiting();
  void Ask(std::function<void()> done, const std::set<int>& only);
  void Become(project::Project next);
  void CarrySettings(project::Project& next) const;
  void Tell(const project::Project& last);  // Tells the engine what has changed since.
  using ChangeEffect = std::function<void(project::Project&, std::vector<project::Effect>&,
                                          std::vector<project::Effect>::iterator)>;
  void EditEffect(const juce::String& what, int effect, const ChangeEffect& change,
                  const juce::String& after = {});
  void TellChains();
  void TellSounds();
  void LookForSounds();                         // Those that can't be read, or can again.
  std::set<juce::String> SoundsToKeep() const;  // Those of the steps of undo too.
  void TellCurves();
  // Whether sound that goes from one track to a bus, or 0 for the mix, goes through a soloed one.
  bool Passes(int from, int to) const;
  // Whether it goes there, to be heard or for a sidechain that hears where it goes.
  bool Opens(int from, int to) const;
  void FollowSolos();
  // The plug-ins that the chosen track is heard through, or that it moves others with.
  std::vector<int> Through() const;
  bool IsOff(int plugin) const;
  bool Lost(int plugin) const;  // And it isn't on its way back.
  juce::Array<juce::PluginDescription> Those(bool (*wanted)(const juce::PluginDescription&)) const;
  void TellMix(int track, engine::Mix mix);
  void TellMixes();
  bool Silenced(const project::Track& track) const;  // By others that are soloed.
  void Kept(const juce::Result& how);
  void Take(int plugin, bool drifted, int turn);  // The settings that the engine has heard.
  void timerCallback() override { Tick(); }

  const juce::File untitled_;
  project::Project song_;
  int groups_ = 0;
  int take_ = 0;  // The last of them that is a take.
  int songs_ = 1;
  std::optional<juce::File> folder_;
  bool changed_ = false;
  bool kept_ = true;               // Or being kept. If not, it has changed since.
  bool ours_ = false;              // What is kept, if anything.
  std::vector<Step> undo_, redo_;  // The next is last.
  int last_id_ = 0;
  // The last settings of each plug-in that has gone, in case it comes back.
  std::vector<std::pair<int, project::Plugin>> gone_;
  juce::String refusal_;
  bool waits_ = false;                 // A change does, for a plug-in to hand over.
  std::function<void()> leaving_;      // That one, unless it came to nothing.
  std::optional<int> choosing_;        // The track that it chooses an instrument for.
  std::vector<Next> next_;             // The changes after it.
  std::future<juce::Result> keeping_;  // The autosave that is under way.
  engine::Timeline timeline_;          // As the engine has it.
  std::map<int, std::vector<engine::Sound>> sounds_;  // The same, by track.
  struct SoundFile {
    juce::int64 size;
    juce::Time time;
    bool reads = false;
  };
  std::map<juce::File, SoundFile> files_;  // Of those, as they were last looked at.
  juce::StringArray lost_;                 // Those that can't be read.
  int track_ = 1;
  bool main_ = false;  // Whether the main track was chosen after that.
  std::set<int> soloed_;
  // Unless none of the song's is: the tracks that have sound from one, and those that one has sound
  // from. A soloed one is both. And the buses that aren't heard, but by a sidechain.
  struct Solos {
    std::set<int> after, before, listened;
  };
  std::optional<Solos> solos_;
  std::optional<std::pair<int, engine::Mix>> tried_;  // For a track, or engine::kMix.
  std::optional<std::pair<int, project::Send>> tried_send_;
  std::map<std::pair<int, int>, int> held_;  // The track of each key, by channel and key.
  int fetches_ = 0;
  std::set<int> asked_;   // The plug-ins that those are of.
  bool slow_ = false;     // As one of them is.
  juce::String trouble_;  // Why it can't be.
  bool looked_ = false;   // For the plug-ins.
  juce::KnownPluginList installed_;
  engine::Engine engine_;
};

}  // namespace studio

#endif
