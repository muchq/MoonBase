#ifndef DOMAINS_MEDIA_APPS_POLYMOON_SYNTH_H
#define DOMAINS_MEDIA_APPS_POLYMOON_SYNTH_H

#include <array>
#include <cstdint>

#include "domains/media/apps/polymoon/patch.h"
#include "domains/media/libs/audio/dsp/drive.h"
#include "domains/media/libs/audio/dsp/envelope.h"
#include "domains/media/libs/audio/dsp/filter.h"
#include "domains/media/libs/audio/dsp/lfo.h"
#include "domains/media/libs/audio/dsp/noise.h"
#include "domains/media/libs/audio/dsp/smoothing.h"
#include "domains/media/libs/audio/dsp/song.h"
#include "domains/media/libs/audio/dsp/stereo.h"
#include "domains/media/libs/audio/dsp/unison.h"
#include "domains/media/libs/audio/dsp/voices.h"
#include "domains/media/libs/audio/routing/routing.h"

// The synth engine. No JUCE, no allocation and no locks, so any of it can run on
// the audio thread.
namespace polymoon {

// The knobs, moving smoothly, for every voice to read.
struct Controls {
  // What the knobs stand at, in the units that add up with the depths.
  struct Values {
    float tune, detune, width, first_level, interval, second_level, noise_level, cutoff_log2,
        resonance, key_track, drive_gain, level, spread, stereo, velocity;
  };

  void Snap(const Patch& patch);
  void Follow(const Patch& patch, float coefficient);

  Values now{};
  audio::Modulation<kSources, kRoutes> depths;
};

// What moves every voice alike.
struct Shared {
  float lfo, wheel, bend_semitones;
};

using audio::Frame;

// One note: two oscillators, each with noise and a filter, the drive they share and two envelopes.
class Voice {
 public:
  // Slides from `from` over the patch's glide. One still sounding carries on from
  // where it is, so that taking it over doesn't click. `place` is where full spread
  // puts it, from -1 on the left to 1.
  void Start(int note, float velocity, float from, float place);
  void Release();
  void Silence();
  // Silences it, but fades what it played under its next note.
  void Drop();
  Frame Next(const Patch& patch, const Controls& controls, const Shared& shared, float sample_rate,
             float noise_gain, float smoothing);

  int note() const { return note_; }
  bool held() const { return held_; }
  bool idle() const { return loudness_.idle() && fading_ <= 0.0f; }

 private:
  int note_ = 0;
  bool held_ = false;
  float glide_ = 0.0f;  // Semitones still to go. Shrinks to nothing.
  float velocity_ = 0.0f;
  float place_ = 0.0f;
  audio::Smoothed struck_;  // The velocity.
  audio::Smoothed moving_;  // Towards its place.
  audio::Unison first_;
  audio::Unison second_;
  audio::Random noise_;
  audio::Filter first_filter_;
  audio::Filter second_filter_;
  audio::DrivePair drive_;
  audio::Envelope loudness_;
  audio::Envelope second_envelope_;
  Frame last_, tail_;    // What it played last, and just before a Drop.
  float fading_ = 0.0f;  // How much of the tail is left, 1 down to 0.
};

class Synth {
 public:
  static constexpr int kVoices = 8;

  void Prepare(float sample_rate);
  // With `retrigger`, starts as if from silence, whatever still sounds.
  void NoteOn(int note, float velocity, bool retrigger = false) {
    retrigger ? voices_.Retrigger(note, velocity) : voices_.NoteOn(note, velocity);
  }
  void NoteOff(int note) { voices_.NoteOff(note); }
  void ReleaseAll() { voices_.ReleaseAll(); }
  void Silence();
  void Bend(float semitones) { bend_semitones_ = semitones; }
  // From 0 to 1.
  void Wheel(float amount) { wheel_ = amount; }
  // Call as each block starts, for an LFO that keeps to the song.
  void Follow(const audio::Song& song, int lfo_sync) { lfo_.Follow(song, lfo_sync); }

  // The next sample, always within +/- 1 on each side.
  Frame Next(const Patch& patch);

  // Where the LFO is in its cycle, 0..1. It runs whether or not a note plays.
  float lfo_phase() const { return lfo_.phase(); }
  // A bit for each voice that sounds.
  std::uint32_t sounding() const { return voices_.sounding(); }

 private:
  audio::Voices<Voice, kVoices> voices_;
  float bend_semitones_ = 0.0f;
  float wheel_ = 0.0f;
  audio::Smoothed wheel_now_;
  float sample_rate_ = 44100.0f;
  float noise_gain_ = audio::WhiteGain(sample_rate_);
  float smoothing_ = 1.0f;
  audio::Lfo lfo_;
  bool quiet_ = true;  // Whether the last sample had no notes in it.
  Controls controls_;
};

}  // namespace polymoon

#endif
