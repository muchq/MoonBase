#ifndef DOMAINS_MEDIA_LIBS_ENGINE_RACK_H
#define DOMAINS_MEDIA_LIBS_ENGINE_RACK_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <utility>
#include <vector>

#include "domains/media/libs/engine/board.h"
#include "domains/media/libs/engine/sequencer.h"
#include "domains/media/libs/engine/timeline.h"

namespace engine {

// Plays plug-ins side by side and mixes them. The audio thread never waits for the others.
class Rack {
 public:
  explicit Rack(Board& board);
  ~Rack();

  // For the message thread. Each plug-in has a number of its own, from 1.

  // How it will be played: `block` is the most samples at once. Not while it plays. What waits is
  // lost, so each plug-in starts with nothing held. `delay` is how many samples later than it is
  // asked for that a block is heard.
  void Prepare(double rate, int block, int delay = 0);
  double rate() const { return rate_; }
  int block() const { return block_; }
  // `plugin` is ready to play, and outlives its place here.
  void Add(int number, juce::AudioProcessor& plugin);
  // Fades it out first, if anything plays. Once this returns, nothing plays it.
  void Remove(int number);

  // The next four are for any thread but the audio thread. They wait for nothing, so they work even
  // while a plug-in hangs.

  // What `number` plays of the song. There need be no such plug-in yet. One that sounds goes on if
  // it is still among them, though it may end elsewhere. Any other that would have begun already
  // waits for the next time round.
  void SetNotes(int number, std::vector<Note> notes);
  // A new tempo keeps the place in the song.
  void SetTimeline(const Timeline& timeline);
  // In ticks. Neither touches what is played by hand, unless the song sounds that key too.
  // Counting in is a bar of clicks before it begins.
  void PlaySong(double from, bool count_in = false);
  void StopSong();

  // On any thread. A message of up to three bytes, for the next block. It lands as far into that as
  // its time was into the last one, so every note is equally late and rhythm survives long blocks.
  void Send(int number, const juce::MidiMessage& message);

  // For the audio thread. Fills all of `out`. `now` is on the clock of the messages' times. What
  // was sent while the song was heard goes on the board too, with its place.
  void Play(float* const* out, int channels, int samples, double now);

 private:
  struct Unit;
  // All that the audio thread plays from. It never changes: another takes its place.
  struct Plan {
    struct Part {
      Unit* unit;
      std::shared_ptr<const Cues> cues;
      int edit;  // Another for each new `cues`.
    };
    std::vector<Part> parts;
    std::shared_ptr<const TempoMap> tempo;
    std::shared_ptr<const MeterMap> meters;
    bool metronome = false;
    int tempo_edit = 0;
    std::optional<Loop> loop;
    double loop_start = 0.0, loop_end = 0.0;  // In seconds.
    bool playing = false;
    double from = 0.0;
    bool count_in = false;
    int start = 0;  // Another each time that the song starts.
    int told = 0;   // And each time that it starts or stops.
  };
  // Where plug-ins ask how far the song is.
  class Place final : public juce::AudioPlayHead {
   public:
    juce::Optional<PositionInfo> getPosition() const override { return info; }
    PositionInfo info;
  };
  // With `changing_` held.
  void Change(const std::function<void(Plan&)>& change);
  void Compile(Plan::Part& part, const TempoMap& tempo);

  // From this sample of what was ever asked for, until the next that is kept.
  struct Heard {
    std::int64_t at;
    double seconds;  // Of the song.
    int pass;        // Or kNone while it doesn't play.
    int told;
  };
  static constexpr int kNone = -1;
  // A key that comes this many seconds before the song begins was meant for its start.
  static constexpr double kEarly = 0.1;

  // For the audio thread.
  void Follow(const Plan& plan);
  bool Runs(const Plan& plan) const { return plan.playing && count_ >= count_end_; }
  // From now on, what is heard is this.
  void Keep(const Plan& plan);
  void Add(const Heard& heard) { heard_[static_cast<size_t>(kept_++) % heard_.size()] = heard; }
  void Capture(const Plan& plan, int number, double time, const std::array<juce::uint8, 3>& data);
  void Click(bool first, int at);
  void PlayClicks(const Plan& plan, float* const* out, int channels, int start, int samples);
  // How much of the loop is left to play, if the song is before its end.
  std::optional<std::int64_t> LeftOfLoop(const Plan& plan) const;
  // Plug-ins hear of a tempo only as a block begins, so one never plays across a change.
  // The tempo, and how many samples it lasts.
  std::pair<double, std::int64_t> TempoNow(const Plan& plan) const;
  void GoRound(const Plan& plan);
  void PlayBlock(const Plan& plan, float* const* out, int channels, int start, int samples);

  Board& board_;
  double rate_ = 48000;
  int block_ = 512;
  std::map<int, std::unique_ptr<Unit>> all_;
  std::mutex changing_;                           // For these, down to `edits_`.
  std::unique_ptr<const Plan> owned_;             // What `plan_` points to.
  std::vector<std::unique_ptr<const Plan>> old_;  // Those that the audio thread may still be in.
  std::atomic<const Plan*> plan_ = nullptr;
  std::atomic<const Plan*> in_use_ = nullptr;  // By the audio thread.
  std::map<int, std::vector<Note>> notes_;     // As they were set, for another tempo.
  Timeline timeline_;
  int edits_ = 0;

  // The audio thread's.
  Clock clock_{rate_};
  int tempo_edit_ = 0, start_ = 0, told_ = 0;  // The last that it followed.
  bool cut_ = false;  // The song has jumped or stopped, so what sounds has to end.
  Place place_;

  std::optional<double> last_;  // When the last block played, if one has.
  int delay_ = 0;
  std::int64_t asked_ = 0, last_asked_ = 0;  // Samples before what plays now, and before `last_`.
  int pass_ = 0;
  // The latest, which is further back than any output's delay. The shortest loop is 2 ms.
  std::array<Heard, 256> heard_{};
  std::int64_t kept_ = 0;
  // The count, in samples, and the beats in it.
  std::int64_t count_ = 0, count_end_ = 0;
  int count_beats_ = 0;
  // The click that sounds: how far it is, and how fast.
  int click_ = std::numeric_limits<int>::max(), click_from_ = 0;
  double click_step_ = 0.0;

  struct Event {
    int number, size;
    double time;
    std::array<juce::uint8, 3> data;
  };
  static constexpr int kMostEvents = 1024;
  std::mutex sending_;  // Only among those that do.
  juce::AbstractFifo waiting_{kMostEvents};
  std::array<Event, kMostEvents> events_{};
};

}  // namespace engine

#endif
