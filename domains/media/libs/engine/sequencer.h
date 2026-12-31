#ifndef DOMAINS_MEDIA_LIBS_ENGINE_SEQUENCER_H
#define DOMAINS_MEDIA_LIBS_ENGINE_SEQUENCER_H

#include <juce_audio_basics/juce_audio_basics.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include "domains/media/libs/engine/timeline.h"

namespace engine {

// A note in seconds, so that the audio thread needn't look up the tempo.
struct Cue {
  Tick at;
  double start, end;
  std::uint8_t key, velocity;
  int order = 0;  // Among all.
};
struct Cues {
  std::vector<Cue> all;     // In the order that they start.
  std::vector<Cue> by_key;  // The same, but all of one key and then the next.
};

// Without those that no keyboard could play.
Cues Compile(const std::vector<Note>& notes, const TempoMap& tempo);

// Where a song that plays has got to. It counts whole samples from where it last jumped, so what
// lands on which one doesn't depend on the blocks.
class Clock {
 public:
  explicit Clock(double rate) : rate_(rate) {}

  void Start(const TempoMap& tempo, double tick);
  // Goes on from the same place at another tempo or rate.
  void Retime(const TempoMap& tempo, double rate);
  // From the end of a loop to its start, keeping the part of a sample that is over.
  void Wrap(double end, double start, Tick at);
  void Advance(const TempoMap& tempo, int samples);

  std::int64_t played() const { return played_; }
  double tick() const { return tick_; }
  double seconds() const { return origin_ + static_cast<double>(played_) / rate_; }
  std::int64_t SampleOf(double seconds) const {
    constexpr double kNever = 1e15;  // Notes can be further away than samples can be counted.
    return std::max<std::int64_t>(0, static_cast<std::int64_t>(std::floor(
                                         std::min((seconds - origin_) * rate_, kNever) + kHalf)));
  }
  bool IsPast(const Cue& cue) const { return IsPast(cue.at, cue.start); }
  bool IsPast(Tick at, double start) const {
    return static_cast<double>(at) < from_ || SampleOf(start) < played_;
  }

 private:
  // What is this far before a sample still lands on it. A bit more than half, so that what is
  // halfway between two always lands on the second, whatever is lost in the sums.
  static constexpr double kHalf = 0.5 + 1e-6;

  double rate_;
  double origin_ = 0.0;  // In seconds of the song, at sample 0.
  double from_ = 0.0;    // The first tick that hadn't played by then.
  std::int64_t played_ = 0;
  // By the tempo that it has gone by: where it is, and what is the first that hasn't played.
  double tick_ = 0.0, next_ = 0.0;
};

// Plays one track's cues, and knows what still sounds. For the audio thread.
class NotePlayer {
 public:
  // The bytes that `out` has room for. Notes that don't fit are left out.
  static constexpr int kRoom = 16 * 1024;

  NotePlayer() { Forget(); }

  // As the song has just jumped to where the clock is: what is held there, in the order that it
  // began, as if it had played up to it.
  void Hold(const Cues& cues, const Clock& clock, juce::MidiBuffer& out);
  // What falls in the next `samples`.
  void Play(const Cues& cues, const Clock& clock, int samples, juce::MidiBuffer& out);
  // Once `cues` or the clock have changed: ends what isn't among them any more.
  void Follow(const Cues& cues, const Clock& clock, juce::MidiBuffer& out);
  void LetGo(juce::MidiBuffer& out);
  // As something else has ended them all.
  void Forget();

 private:
  static constexpr std::int64_t kSilent = -1;
  // Whether there was room for it. Whatever sounds has to have room to end.
  bool Begin(const Cue& cue, std::int64_t start, const Clock& clock, juce::MidiBuffer& out);
  void End(size_t key, std::int64_t at, juce::MidiBuffer& out);
  // Those that end by `last`.
  void EndBy(std::int64_t last, std::int64_t now, juce::MidiBuffer& out);

  std::array<std::int64_t, 128> ends_;  // By key, in the clock's samples.
  std::array<Tick, 128> began_{};       // The start of what sounds.
  int sounding_ = 0;
  std::int64_t soonest_ = 0;  // None ends before this.
};

// Whether any of the notes is heard if just this much of the song plays.
bool AnySound(const std::vector<Note>& notes, const TempoMap& tempo, double rate, Loop part);

}  // namespace engine

#endif
