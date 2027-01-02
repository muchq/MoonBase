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
#include <set>
#include <span>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "domains/media/libs/engine/board.h"
#include "domains/media/libs/engine/chain.h"
#include "domains/media/libs/engine/curve.h"
#include "domains/media/libs/engine/delay.h"
#include "domains/media/libs/engine/mix.h"
#include "domains/media/libs/engine/nonblocking.h"
#include "domains/media/libs/engine/sequencer.h"
#include "domains/media/libs/engine/sound_player.h"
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
  // Fades it out first, if anything plays. Once this returns, nothing plays it. If it is added
  // again it has the notes, mix and curves that it had.
  void TakeOut(int number);
  // Forgets those too.
  void Remove(int number);
  // What each track, each bus and the mix goes through, and where that goes. A plug-in is an effect
  // if a chain has it as it is added, and it is passed by until then. What goes to a bus that isn't
  // there goes into the mix, unless it is sent there too. Nothing clicks as the chains change, so
  // it may wait for what leaves its place to fade out.
  void SetChains(const Chains& chains);
  // Hears of any plug-in that has become later or earlier.
  void FollowLatency();
  // Whether a curve or a signal has moved a parameter of a plug-in since this was last asked.
  bool TakeMoved(int number);
  // Those of its parameters that have a curve.
  std::set<const juce::AudioProcessorParameter*> Curved(int number);
  // How many samples late all that goes into the mix is, so that it is in time, and how many more
  // the mix is.
  struct Latency {
    int tracks = 0, mix = 0;
  };
  Latency latency();
  // How late the sound of a track or a bus, by its number, is in the bus or the mix that it goes
  // to.
  int Arrives(int number);

  // The next seven are for any thread but the audio thread. They wait for nothing, so they work
  // even while a plug-in hangs.

  // What `number` plays of the song. There need be no such plug-in yet. One that sounds goes on if
  // it is still among them, though it may end elsewhere. Any other that would have begun already
  // waits for the next time round.
  void SetNotes(int number, std::vector<Note> notes);
  // What a bus plays of the song, besides what comes to it. Each is heard as the song gets to it,
  // however late that is, and only if it is at the rate that this plays at.
  void SetSounds(int number, std::vector<PlacedSound> sounds);
  // The same goes for how it, a bus or all of kMix is mixed. One that sounds gets there without a
  // click.
  void SetMix(int number, const Mix& mix);
  // What of that, and of the plug-in, changes by itself as the song plays. It is where it would be
  // in the song for the sound that it changes, however late that is. While the song stands still,
  // curves leave volume and pan where they were, and a plug-in can be turned by hand. Signals go
  // on.
  void SetCurves(int number, const Curves& curves);
  // A new tempo keeps the place in the song.
  void SetTimeline(const Timeline& timeline);
  // In ticks. Neither touches what is played by hand, unless the song sounds that key too.
  // Counting in is a bar of clicks before it begins, at the tempo there is as it is told.
  void PlaySong(double from, bool count_in = false);
  void StopSong();

  // On any thread. A message of up to three bytes, for the next block. It lands as far into that as
  // its time was into the last one, so every note is equally late and rhythm survives long blocks.
  void Send(int number, const juce::MidiMessage& message);

  // Gets what a track or a bus adds to where it goes, but not what it sends besides, or silence if
  // there is none with that number, on as many channels as the mix has.
  struct Tap {
    int number;
    float* const* out;
  };
  // For the audio thread. Fills all of `out`, and `taps`. `now` is on the clock of the messages'
  // times. What was sent while the song was heard goes on the board too, with its place.
  void Play(float* const* out, int channels, int samples, double now,
            std::span<const Tap> taps = {}) ENGINE_NONBLOCKING;

 private:
  // What may have to fade out before it goes.
  struct Fading {
    std::atomic<bool> leaves = false, gone = false;
  };
  struct Unit;
  struct Strip;
  struct Way;
  struct Moves;
  struct Level;
  struct History;
  struct Sounds;
  // All that the audio thread plays from. It never changes: another takes its place.
  struct Plan {
    // What a Signal comes to: some of what the instrument of an earlier part played.
    struct Pull {
      std::shared_ptr<const History> of;
      int channel;
      float depth;
      int wait;  // So that it comes in time with the sound that it changes.
    };
    // Those to a parameter, by its place among those of its Moves.
    struct Pulled {
      size_t place;
      std::vector<Pull> pulls;
    };
    struct Effect {
      Unit* unit;
      bool on;
      int late;
      Delay* line;  // For the sound that goes past it, if it is late.
      std::shared_ptr<const Moves> moves;
      int after = 0;  // How late what comes to it is.
      std::vector<Pulled> pulled = {};
    };
    // Into another part, the mix or a sidechain.
    struct Route {
      Way* way;
      int to = -1;          // By its place among the parts, or the mix.
      Unit* ear = nullptr;  // Or the effect that hears it.
      float gain = 1.0f;
      int wait = 0;           // So that it comes in time with the rest there.
      Delay* line = nullptr;  // For that, once it ever had to.
      std::vector<Pull> volume = {}, pan = {};
      std::shared_ptr<const Level> level = {};  // On top of `gain`, for a send.
    };
    struct Part {
      int number;
      Unit* unit;  // Unless it is a bus.
      std::shared_ptr<const Cues> cues;
      int edit;  // Another for each new `cues`.
      Mix mix = {};
      std::array<float, 2> gains = {};          // Of that.
      std::shared_ptr<const Moves> moves = {};  // Of that and the instrument, if any.
      Strip* strip = nullptr;
      bool silent = false;
      std::vector<Effect> effects = {};
      int head = 0;                  // How long its own sound waits before those.
      Delay* line = nullptr;         // For that, once it ever had to.
      int late = 0;                  // After them.
      int arrives = 0;               // Where it goes out to.
      std::vector<Route> outs = {};  // The first is that. The rest are what it sends.
      std::vector<Route> ears = {};  // Those that hear it, before its volume.
      std::vector<Pulled> pulled = {};
      std::vector<int> follows = {};              // As its Chain has them.
      int lets_go = 0;                            // Every key ends as this changes.
      std::shared_ptr<History> history = {};      // If others have signals from it.
      std::shared_ptr<const Sounds> sounds = {};  // Of a bus, if it ever had any.
    };
    std::vector<Part> parts;  // Each after all that it has sound from.
    Part mix{kMix, nullptr, nullptr, 0};
    Latency latency;
    Delay* clicks = nullptr;  // As a part's.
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
  // What `number` has in `timed_`.
  void CompileSounds(int number, const TempoMap& tempo);
  // What `number` has in `moves_`.
  void CompileMoves(int number, const TempoMap& tempo);
  // Those of `sends_` that aren't as `chains_` has them.
  void CompileSends(const TempoMap& tempo);
  void Route(Plan& plan);
  // Puts each part after those that it has sound from.
  void Sort(Plan& plan);
  // What `from` has to `to`, a part or an effect. A new one has this gain.
  Way& WayOf(int from, int to, bool ear, float gain);
  // What is heard now and wouldn't be with `chains`. With `changing_` held.
  std::vector<Fading*> Closing(const Chains& chains);
  // Once LeaveOld has returned.
  void DropUnused();
  // Those of `chain` that are there, and how late they are together.
  std::pair<std::vector<Plan::Effect>, int> Find(const Chain& chain);
  int Latest() const;
  std::unique_ptr<Delay> MakeDelay(int most) const;
  bool Routed(const Unit& unit) const;

  // Until none of them sounds, if anything plays.
  void FadeOut(const std::vector<Fading*>& all);
  // Until the audio thread has left every plan but the latest.
  void LeaveOld() const;

  // What the song played in one go, at one tempo.
  struct Stretch {
    std::int64_t at;  // In samples of all that was ever asked for.
    int length;
    double tick, end;
    int pass, told;
    std::int64_t played;  // As the song counts them.
    Samples samples;
    int tempo_edit;  // Of the tempo that those are by.
  };
  // A key that comes this many seconds before the song begins was meant for its start.
  static constexpr double kEarly = 0.1;

  // For the audio thread.
  void Follow(const Plan& plan);
  bool Runs(const Plan& plan) const { return plan.playing && asked_ >= begins_; }
  void Keep(const Stretch& stretch) {
    kept_[static_cast<size_t>(keeps_++) % kept_.size()] = stretch;
  }
  void Capture(const Plan& plan, int number, double time, const std::array<juce::uint8, 3>& data);
  void PlayClicks(const Plan& plan, float* const* out, int channels, int start, int samples);
  // How much of the loop is left to play, if the song is before its end.
  std::optional<std::int64_t> LeftOfLoop(const Plan& plan) const;
  // Plug-ins hear of a tempo only as a block begins, so one never plays across a change.
  // The tempo, and how many samples it lasts.
  std::pair<double, std::int64_t> TempoNow(const Plan& plan) const;
  void GoRound(const Plan& plan);
  // Where in the song the next `samples` were, for sound that is `late`. Calls `with` for each part
  // of them that is in one go: where it begins and how long it is, its first sample as the song
  // counts them, by what that counts, and whether the song played. If not, it is where it stood.
  template <typename With>
  void EachPlace(const Plan& plan, int late, int samples, With with) const;
  // As the song is so many samples further.
  void SetPlace(const Plan& plan, int further);
  // Asks for `audio` in as many parts as it takes to turn the plug-in on time.
  void Run(const Plan& plan, Unit& unit, const Moves* moves,
           const std::vector<Plan::Pulled>& pulled, int late, juce::AudioBuffer<float>& audio);
  // Volume, pan and the level of a send, for a part that has any of them moving, as `route` has its
  // sound. Puts `from` in `to`, which may be the same.
  void PlayMoves(const Plan& plan, const Plan::Part& part, const Plan::Route& route, bool silent,
                 const std::array<const float*, 2>& from, float* const* to, int channels,
                 int samples);
  void PlayBlock(const Plan& plan, float* const* out, int channels, int start, int samples,
                 std::span<const Tap> taps);
  // Where one of the ways out of a part goes, as loud as that is and `silent` lets it be. Returns
  // the peak.
  float PlayOut(const Plan& plan, const Plan::Part& part, const Plan::Route& route, bool silent,
                const std::array<const float*, 2>& own, float* const* out, int channels, int start,
                int samples, const Tap* tap);
  // The same sound, in time with the rest where `route` goes. It may be in `past_`.
  std::array<const float*, 2> Wait(const Plan::Route& route,
                                   const std::array<const float*, 2>& from, int samples);
  // Adds two sides of sound to where `route` goes, as loud as `last` at first and `now` at last.
  void PlayRoute(const Plan& plan, const Plan::Route& route,
                 const std::array<const float*, 2>& from, const std::array<float, 2>& last,
                 const std::array<float, 2>& now, float* const* out, int channels, int start,
                 int samples, const Tap* tap);
  // Works on two sides.
  void PlayEffect(const Plan& plan, const Plan::Effect& effect, float* const* both, int samples);
  void PlayMix(const Plan& plan, float* const* out, int channels, int start, int samples);

  Board& board_;
  double rate_ = 48000;
  int block_ = 512;
  std::map<int, std::unique_ptr<Unit>> all_;
  std::mutex changing_;                           // For these, down to `edits_`.
  std::unique_ptr<const Plan> owned_;             // What `plan_` points to.
  std::vector<std::unique_ptr<const Plan>> old_;  // Those that the audio thread may still be in.
  std::atomic<const Plan*> plan_ = nullptr;
  std::atomic<const Plan*> in_use_ = nullptr;           // By the audio thread.
  std::map<int, std::vector<Note>> notes_;              // As they were set, for another tempo.
  std::map<int, std::vector<PlacedSound>> sounds_;      // So are these.
  std::map<int, std::shared_ptr<const Sounds>> timed_;  // The same, at this tempo.
  std::map<int, Mix> mixes_;                            // For those that have yet to come.
  std::map<int, Curves> curves_;                        // So are these.
  Chains chains_;                                       // And these.
  std::map<int, std::shared_ptr<History>> histories_;   // Of those that others have signals from.
  std::map<int, std::shared_ptr<const Moves>> moves_;   // The curves of those here, at this tempo.
  // The curves of the sends, by who sends and where to, at this tempo.
  std::map<std::pair<int, int>, std::shared_ptr<const Level>> sends_;
  int last_moves_ = 0;
  std::map<int, int> lets_go_;                    // How often each has had to end every key.
  std::map<int, Unit*> here_;                     // All that aren't gone.
  std::map<int, std::unique_ptr<Strip>> strips_;  // By the number of their part.
  std::map<std::tuple<int, int, bool>, std::unique_ptr<Way>> ways_;
  std::unique_ptr<Delay> clicks_;
  Timeline timeline_;
  int edits_ = 0;

  // The audio thread's.
  Clock clock_{rate_};
  int tempo_edit_ = 0, start_ = 0, told_ = 0;  // The last that it followed.
  bool cut_ = false;     // The song has jumped or stopped, so what sounds has to end.
  bool jumped_ = false;  // And what is held where it is now has yet to sound.
  Place place_;
  bool fresh_ = true;  // Nothing has played yet, so nothing has to change gently.
  Fading mix_;         // All of it.
  juce::AudioBuffer<float> both_{2, block_}, past_{2, block_}, pulled_{2, block_};

  std::optional<double> last_;  // When the last block played, if one has.
  int delay_ = 0;
  std::int64_t asked_ = 0, last_asked_ = 0;  // Samples before what plays now, and before `last_`.
  int pass_ = 0;
  // The latest, for longer than any sound is late: more than two seconds of blocks of 16 at 192
  // kHz.
  std::vector<Stretch> kept_{size_t{1} << 15};
  std::int64_t keeps_ = 0;
  // Where the song begins, in samples as `asked_`, and how long the count before that is.
  std::int64_t begins_ = 0, count_ = 0;
  int count_beats_ = 0;
  int click_ = std::numeric_limits<int>::max();  // How far the one that sounds is.
  double click_step_ = 0.0;

  std::atomic<bool> plays_ = false;  // As far as Remove knows.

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
