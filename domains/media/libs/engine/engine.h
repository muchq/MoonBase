#ifndef DOMAINS_MEDIA_LIBS_ENGINE_ENGINE_H
#define DOMAINS_MEDIA_LIBS_ENGINE_ENGINE_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <map>
#include <memory>
#include <optional>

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
    juce::MemoryBlock settings;  // As the plug-in last had them, even one that crashed.
    State state = State::kLoading;
    juce::String error = {};
    int request = 0;  // Tells what an earlier plug-in here still had to say from this one's.
  };

  // `program` calls Serve. A plug-in may take `patience` to load or to hand over its settings.
  explicit Engine(juce::File program,
                  juce::RelativeTime patience = juce::RelativeTime::seconds(30));
  ~Engine() override;

  // A track or the engine has changed.
  std::function<void()> on_change = [] {};

  // By number, from 1.
  const std::map<int, Track>& tracks() const { return tracks_; }
  // Loads a plug-in, in place of any that the track has.
  void Set(int track, const juce::PluginDescription& plugin, const juce::MemoryBlock& settings);
  void Remove(int track);
  // Tries one that is off again.
  void TurnOn(int track);

  // A note, or anything else of up to three bytes.
  void Play(int track, const juce::MidiMessage& message);

  // The loudest sample since the last call.
  float TakePeak();

  // It can't run, or keeps dying with no plug-in to blame. Nothing plays until Start.
  bool stopped() const { return process_ == nullptr; }
  void Start();

  // Every kTickMs: hears from the engine, and starts it again if it has died.
  void Tick();
  static constexpr int kTickMs = 20;

 private:
  struct Death {
    int track;  // Or 0 if nobody is to blame.
    State state;
  };
  void Launch();
  // If the engine has died, or might as well have.
  std::optional<Death> FindDeath();
  void Load(int track);
  void Hear(const juce::MemoryBlock& message);
  void timerCallback() override { Tick(); }

  const juce::File program_;
  const int patience_;  // In ticks.
  std::map<int, Track> tracks_;
  int requests_ = 0;
  std::unique_ptr<Process> process_;
  int age_ = 0;          // Of the process, in ticks.
  int unexplained_ = 0;  // Deaths in a row that no plug-in is to blame for.
  bool changed_ = false;
  // How long each thread has been in the same call, in ticks.
  struct Watch {
    unsigned turns = 0;
    int still = 0;
  } audio_, message_;
};

}  // namespace engine

#endif
