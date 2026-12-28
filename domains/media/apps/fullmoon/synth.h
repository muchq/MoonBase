#ifndef DOMAINS_MEDIA_APPS_FULLMOON_SYNTH_H
#define DOMAINS_MEDIA_APPS_FULLMOON_SYNTH_H

#include <array>
#include <cstdint>

#include "domains/media/apps/fullmoon/patch.h"
#include "domains/media/libs/audio/dsp/envelope.h"
#include "domains/media/libs/audio/dsp/ladder.h"
#include "domains/media/libs/audio/dsp/lfo.h"
#include "domains/media/libs/audio/dsp/smoothing.h"
#include "domains/media/libs/audio/dsp/song.h"
#include "domains/media/libs/audio/dsp/stereo.h"
#include "domains/media/libs/audio/dsp/voices.h"
#include "domains/media/libs/audio/routing/routing.h"

// The synth engine. No JUCE, no allocation and no locks, so any of it can run on
// the audio thread.
namespace fullmoon {

using audio::Frame;

// How far an operator at full level pushes the phase of one it modulates, in radians.
inline constexpr float kDeepest = 10.0f;
inline constexpr float kDeepestDrive = 24.0f;  // Into the filter, in dB.

// How high each source is, from -1 to 1.
using Levels = audio::Modulation<kSources, kRoutes>::Levels;

// The knobs, moving smoothly, for every voice to read.
struct Controls {
  // What the knobs stand at, in the units that add up with the depths. All floats.
  struct Values {
    std::array<float, kOperators> ratio, level, heard;
    std::array<std::array<float, kOperators>, kOperators> into;     // As in Algorithm.
    std::array<std::array<float, kWaves.size()>, kOperators> wave;  // How much of each.
    float feedback, tune, gain, spread, velocity;
    float filtered;  // 0 with the filter off, 1 with it on.
    float cutoff_log2, resonance, drive_db, key_track;
  };

  void Snap(const Patch& patch);
  void Follow(const Patch& patch, float coefficient);

  Values now{};
  audio::Modulation<kSources, kRoutes> depths;
};

// One note: four waves, with an envelope each.
class Voice {
 public:
  // Slides from `from` over the patch's glide. One still sounding carries on from
  // where it is, so that taking it over doesn't click. `place` is where full spread
  // puts it, from -1 on the left to 1.
  void Start(int note, float velocity, float from, float place);
  void Release();
  void Silence();
  Frame Next(const Patch& patch, const Controls& controls, const Levels& levels,
             float bend_semitones, float sample_rate, float smoothing);

  int note() const { return note_; }
  bool held() const { return held_; }
  bool idle() const { return !sounding_; }
  // How far up each operator's envelope is, 0..1.
  const std::array<float, kOperators>& levels() const { return levels_; }

 private:
  struct Playing {
    double phase = 0.0;  // In cycles. A float drifts on low notes.
    audio::Envelope envelope;
  };

  int note_ = 0;
  bool held_ = false;
  bool sounding_ = false;
  float glide_ = 0.0f;  // Semitones still to go. Shrinks to nothing.
  float velocity_ = 0.0f;
  float place_ = 0.0f;
  audio::Ladder filter_;
  audio::Smoothed gain_;
  audio::Smoothed moving_;  // Towards its place.
  std::array<Playing, kOperators> operators_;
  std::array<float, 2>
      fed_back_{};  // The last two samples of the last operator's phase, as a sine.
  std::array<float, kOperators> levels_{};
};

class Synth {
 public:
  static constexpr int kVoices = 8;

  void Prepare(float sample_rate);
  void NoteOn(int note, float velocity) { voices_.NoteOn(note, velocity); }
  void NoteOff(int note) { voices_.NoteOff(note); }
  void ReleaseAll() { voices_.ReleaseAll(); }
  void Silence();
  void Bend(float semitones) { bend_semitones_ = semitones; }
  // Call as each block starts, for the LFOs that keep to the song.
  void Follow(const audio::Song& song, const Patch& patch) {
    for (size_t i = 0; i < lfos_.size(); ++i) lfos_[i].Follow(song, patch.swings[i].sync);
  }

  // The next sample, always within +/- 1 on each side.
  Frame Next(const Patch& patch);

  // A bit for each voice that sounds.
  std::uint32_t sounding() const { return voices_.sounding(); }
  // The last note struck.
  const Voice& newest() const { return voices_.newest(); }

 private:
  audio::Voices<Voice, kVoices> voices_;
  float bend_semitones_ = 0.0f;
  float sample_rate_ = 44100.0f;
  float smoothing_ = 1.0f;
  std::array<audio::Lfo, kSources.size()> lfos_;
  bool quiet_ = true;  // Whether the last sample had no notes in it.
  Controls controls_;
};

// A sound's filter for middle C, with nothing moving it.
audio::LadderSettings LadderOf(const Patch& patch);

// A sound's wave before its filter, `cycles` into a low note struck hard, with every envelope at
// the top and nothing moving it. For drawing.
float Shape(const Patch& patch, float cycles);

}  // namespace fullmoon

#endif
