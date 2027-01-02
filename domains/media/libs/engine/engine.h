#ifndef DOMAINS_MEDIA_LIBS_ENGINE_ENGINE_H
#define DOMAINS_MEDIA_LIBS_ENGINE_ENGINE_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <vector>

#include "domains/media/libs/engine/chain.h"
#include "domains/media/libs/engine/curve.h"
#include "domains/media/libs/engine/devices.h"
#include "domains/media/libs/engine/mix.h"
#include "domains/media/libs/engine/sound.h"
#include "domains/media/libs/engine/timeline.h"
#include "domains/media/libs/engine/watchdog.h"

namespace engine {

class Process;

// Plays plug-ins in a process of its own. When one crashes or hangs, the rest load again by
// themselves with their latest settings, and that one stays off. For the message thread.
class Engine final : private juce::Timer {
 public:
  enum class State {
    kLoading,
    kPlaying,
    kFailed,   // It couldn't be loaded, and `error` says why.
    kCrashed,  // Off until TurnOn. So is the next.
    kHung,
  };
  struct Track {
    juce::PluginDescription plugin;
    juce::MemoryBlock settings;  // As the plug-in last sent them, soon after each change.
    State state = State::kLoading;
    juce::String error = {};
    bool lost = false;                       // It crashed or hung, and hasn't played since.
    bool sidechain = false;                  // It has one, which is known once it has played.
    std::vector<Parameter> parameters = {};  // That can have curves. So are these.
    std::vector<std::string> outputs = {};   // What it plays, channel by channel. And these.
    int main = 0;                            // As many of them, from the first, are what is heard.
  };

  // `program` calls Help. A plug-in may take `patience` to load or to hand over its settings.
  explicit Engine(juce::File program, Choice choice = {},
                  juce::RelativeTime patience = juce::RelativeTime::seconds(30));
  ~Engine() override;

  // A track, a device or the engine has changed, other than settings.
  std::function<void()> on_change = [] {};
  // The settings of this track have, or have `drifted`, if that is likely to be only its curves. If
  // the player changed them, a drag or a choice of theirs has one `turn`, which no other has, or 0.
  std::function<void(int track, bool drifted, int turn)> on_settings = [](int, bool, int) {};

  // The player has taken hold of a knob in the window of this track's plug-in, which has the curve
  // of that ID if it has any.
  std::function<void(int track, const std::string& parameter)> on_touched =
      [](int, const std::string&) {};

  // Which of the computer's keys are held now in the window of a plug-in, which has no use for
  // them: letters, a semicolon and a space.
  std::function<void(const juce::String& held)> on_keys = [](const juce::String&) {};
  // The player has asked for Undo, or to do it `again`, in the window of a plug-in.
  std::function<void(bool again)> on_undo = [](bool) {};

  // Something that was played by hand while the song was heard, and where that was. A key that is
  // held as the song stops isn't heard to end.
  struct Heard {
    int track;
    double tick;
    int pass;  // How many times the loop had gone round since PlaySong.
    juce::MidiMessage message;
  };
  std::function<void(const Heard&)> on_played = [](const Heard&) {};
  // Calls it for all that there is so far, as Tick does.
  void TakePlayed();
  // The plug-in of this track has gone, and every key that was held on it with it. None of them is
  // heard to end.
  std::function<void(int track)> on_cut = [](int) {};

  // By number, from 1. The effects are among them.
  const std::map<int, Track>& tracks() const { return tracks_; }
  // Loads a plug-in, in place of any that the track has.
  void Set(int track, const juce::PluginDescription& plugin, const juce::MemoryBlock& settings);
  void Remove(int track);
  // Gives the plug-in that it has other settings, as it plays.
  void Restore(int track, const juce::MemoryBlock& settings);
  // Tries one that is off, or that couldn't be loaded, again.
  void TurnOn(int track);

  const juce::File& program() const { return program_; }

  // Opens the plug-in's own window, or brings it to the front. The player closes it.
  void Show(int track);

  // Calls `done` once `tracks` has the latest settings, those that a plug-in didn't say it had
  // changed too. One that is slow to save is waited for until it counts as hung. With `only`, just
  // those tracks have theirs.
  void Fetch(std::function<void()> done, const std::set<int>& only = {});

  // A note, or anything else of up to three bytes.
  void Play(int track, const juce::MidiMessage& message);

  // What a track plays of the song, whichever plug-in it has. There need be none on it yet.
  void SetNotes(int track, std::vector<Note> notes);
  // What one without a plug-in plays, if its chain is a bus. Each file is heard once it is read,
  // and one that can't be is silent.
  void SetSounds(int track, std::vector<Sound> sounds);
  // Tries the files that couldn't be read again, as they may have changed.
  void ReadSoundsAgain() {
    for (const auto& [track, sounds] : sounds_) SendSounds(track);
  }
  // How it goes into the mix, in the same way. Or how all of it does, for kMix.
  void SetMix(int track, const Mix& mix);
  // What of that, and of the plug-in, changes by itself as the song plays.
  void SetCurves(int track, Curves curves);
  // The effects that each track, each bus and kMix goes through, and where it goes after them. All
  // of the numbers are ours, and those of effects and buses are no track's. An effect is Set like a
  // track, once it is here. While one that isn't off here is lost, nothing comes out of what it is
  // on. Any other that doesn't play is passed by.
  void SetChains(Chains chains);
  void SetTimeline(const Timeline& timeline);
  // From here on, in ticks, after a bar of clicks if it counts in. If a plug-in crashes it goes on
  // from there once the rest have loaded.
  void PlaySong(double from, bool count_in = false);
  void StopSong();
  bool playing() const { return playing_; }
  // How far the song is, or where it stopped. For the screen: it is up to kTickMs old.
  double position() const { return position_; }
  // How many times the loop has gone round since PlaySong, through any crash.
  int pass() const { return pass_; }
  // The beats left of the count before it begins.
  int count() const { return count_; }

  // Plays this track from the keyboards, and no other. There need be nothing on it yet.
  void Listen(int track);

  // What there is to play through and from, once the engine has said so.
  const Devices& devices() const { return devices_; }
  void Choose(const Choice& choice);
  const Choice& choice() const { return choice_; }

  // The loudest sample since the last call.
  float TakePeak();
  // The same of what this track, or bus, adds to where it goes.
  float TakePeak(int track);

  // The most of its time that the sound has taken since the last call, where 1 is all of it.
  float TakeLoad();
  // How many samples of sound files the disk was too slow for since the last call, on any track.
  int TakeLacked();
  // Whether anything has come from a MIDI keyboard since the last call.
  bool TakeReceived();

  // It can't run, or died soon after it began to play three times in a row with no plug-in to
  // blame. Nothing plays until Start.
  bool stopped() const { return process_ == nullptr; }
  void Start();

  // Every kTickMs: hears from the engine, and starts it again if it has died.
  void Tick();
  static constexpr int kTickMs = 20;

 private:
  void Launch();
  void Load(int track);
  void Unload(int track);
  void SendChoice();
  void SendNotes(int track);
  void SendSounds(int track);
  void SendSounds(int track, const std::vector<Sound>& sounds);
  void SendMix(int track);
  void SendCurves(int track);
  // Whether the engine knows it, as a plug-in or a bus.
  bool There(int track) const;
  void SendChains();
  // The engine's number for the plug-in of a track, or for a bus. A track without one has a number
  // that nothing plays.
  int NumberOf(int track) const;
  void SendTimeline();
  void SendListening();
  // Or the end, if it is of a plug-in that has gone.
  std::map<int, Track>::iterator TrackOf(int plugin);
  void Fetched();
  void SendPlay();
  void Hear(const juce::MemoryBlock& message);
  void timerCallback() override { Tick(); }

  const juce::File program_;
  const int patience_;  // In ticks.
  Choice choice_;
  Devices devices_;
  int listening_ = 0;  // Or 0 for none.
  std::map<int, Track> tracks_;
  // The engine's number for each track's plug-in. Never used again, so nothing is taken for the
  // next one's.
  std::map<int, int> numbers_;
  int last_number_ = 0;
  std::unique_ptr<Process> process_;
  std::optional<Watchdog> watchdog_;  // Of that.
  std::map<int, std::vector<Note>> notes_;
  std::map<int, std::vector<Sound>> sounds_;
  std::map<int, Mix> mixes_;
  std::map<int, Curves> curves_;
  Chains chains_;
  Timeline timeline_;
  bool playing_ = false;
  bool resuming_ = false;  // Once all have loaded.
  double position_ = 0.0;
  bool counts_in_ = false;  // It has yet to begin.
  int pass_ = 0, count_ = 0;
  int passes_ = 0;       // Before this process.
  int told_ = 0;         // How often this process was, to play or stop.
  int played_ = 0;       // For how long, once all had loaded, in ticks.
  int unexplained_ = 0;  // Deaths in a row that no plug-in is to blame for.
  bool changed_ = false;
  struct Change {
    bool drifted = true;
    int turn = 0;
  };
  std::map<int, Change> heard_;         // Whose settings have.
  std::vector<bool> undos_;             // That were asked for, or to do it again.
  std::map<int, int> restoring_;        // How many times each is, by the engine's number for it.
  std::pair<int, int> last_turn_ = {};  // By that number, and the turn by its own count.
  int turn_ = 0;                        // By ours.
  std::vector<std::function<void()>> fetching_;
  int asked_ = 0, answered_ = 0;  // The last of them, by number.
};

}  // namespace engine

#endif
