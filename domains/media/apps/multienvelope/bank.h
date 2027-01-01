#ifndef DOMAINS_MEDIA_APPS_MULTIENVELOPE_BANK_H
#define DOMAINS_MEDIA_APPS_MULTIENVELOPE_BANK_H

#include <array>
#include <bitset>
#include <cstddef>
#include <optional>

#include "domains/media/apps/multienvelope/envelope.h"
#include "domains/media/apps/multienvelope/lfo.h"
#include "domains/media/apps/multienvelope/shape.h"
#include "domains/media/libs/audio/dsp/lfo.h"
#include "domains/media/libs/audio/dsp/smoothing.h"
#include "domains/media/libs/audio/dsp/song.h"

namespace multienvelope {

inline constexpr size_t kEnvelopes = 4;
inline constexpr size_t kLfos = 4;
// The envelopes first.
inline constexpr size_t kOutputs = kEnvelopes + kLfos;

struct EnvelopeSettings {
  bool custom = false;  // Plays its drawn shape, not the ADSR.
  Adsr adsr;
  float length_s = 1.0f;     // Of the drawn shape.
  bool every_note = true;    // Or only a note struck with no other key down.
  float amount = 1.0f;       // 0..1
  bool upside_down = false;  // Down from 1, where it then rests.

  bool operator==(const EnvelopeSettings&) const = default;
};

struct LfoSettings {
  Wave wave = Wave::kSine;
  float hz = 1.0f;
  int sync = 0;  // Which of audio::kNoteLengths a cycle lasts. The first is none, and `hz` counts.
  audio::LfoRun run = audio::LfoRun::kFree;
  bool one_way = false;  // Between 0 and 1, not -1 and 1.
  float amount = 1.0f;   // 0..1

  bool operator==(const LfoSettings&) const = default;
};

struct Patch {
  std::array<EnvelopeSettings, kEnvelopes> envelopes;
  std::array<LfoSettings, kLfos> lfos;

  bool operator==(const Patch&) const = default;
};

// What each output plays when it is set to its drawn shape.
using Shapes = std::array<Shape, kOutputs>;
using Levels = std::array<float, kOutputs>;

// Every envelope and LFO, played by the same keys. An envelope is between 0 and 1, and an LFO
// between -1 and 1 unless it is set one way.
class Bank {
 public:
  Bank();

  void Prepare(float sample_rate);
  // No keys, every envelope at rest and every LFO where it began, at once.
  void Reset();

  // Before the samples of each block. Both are read until the next, and by a reset, so must
  // last that long.
  void StartBlock(const Patch& patch, const Shapes& shapes, const audio::Song& song);
  void NoteOn(int note);
  void NoteOff(int note);
  void ReleaseAll();
  // A sample of every output.
  const Levels& Next();

  // Where every output is when nothing plays it. An LFO's is the middle of its swing, or the
  // bottom of one that goes one way.
  Levels Rest() const;

  // The last sample of an output.
  float level(size_t output) const { return levels_[output]; }
  // For a picture: where an envelope is in its shape, as Envelope::place, and an LFO in its
  // cycle, 0..1.
  float place(size_t envelope) const { return envelopes_[envelope].place(); }
  float phase(size_t lfo) const { return lfos_[lfo].phase(); }
  // The shape an envelope plays, drawn or not.
  const Timed& playing(size_t envelope) const { return timed_[envelope]; }

 private:
  void ReleaseEnvelopes();

  float sample_rate_ = 48000.0f;
  float smoothing_ = 1.0f;
  const Patch* patch_;
  const Shapes* shapes_;
  std::array<Timed, kEnvelopes> timed_;
  std::array<Envelope, kEnvelopes> envelopes_;
  std::array<Lfo, kLfos> lfos_;
  std::array<audio::Smoothed, kOutputs> amounts_;
  bool settled_ = false;  // Whether the amounts have been anywhere yet.
  std::bitset<128> keys_;
  // Where the song will be if it just plays on, in quarter notes, and how far a sample takes it.
  std::optional<double> expected_;
  double quarters_a_sample_ = 0.0;
  audio::Song song_;  // As the last block began.
  Levels levels_{};
};

}  // namespace multienvelope

#endif
