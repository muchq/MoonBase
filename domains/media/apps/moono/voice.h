#ifndef DOMAINS_MEDIA_APPS_MOONO_VOICE_H
#define DOMAINS_MEDIA_APPS_MOONO_VOICE_H

#include "domains/media/apps/moono/patch.h"
#include "domains/media/libs/audio/dsp/drive.h"
#include "domains/media/libs/audio/dsp/envelope.h"
#include "domains/media/libs/audio/dsp/filter.h"
#include "domains/media/libs/audio/dsp/lfo.h"
#include "domains/media/libs/audio/dsp/noise.h"
#include "domains/media/libs/audio/dsp/note_stack.h"
#include "domains/media/libs/audio/dsp/oscillator.h"
#include "domains/media/libs/audio/dsp/smoothing.h"
#include "domains/media/libs/audio/dsp/song.h"
#include "domains/media/libs/audio/dsp/unison.h"
#include "domains/media/libs/audio/routing/routing.h"

// The synth engine: an oscillator and its sub, noise, a filter and two envelopes. No
// JUCE, no allocation and no locks, so any of it can run on the audio thread.
namespace moono {

// Plays the most recent held note. Releasing it returns to the one before.
// Overlapping notes are legato: the pitch glides and the envelopes carry on.
class Voice {
 public:
  void Prepare(float sample_rate);
  // With `glide`, slides from the last note even if its key is up.
  // With `retrigger`, starts as if from silence, whatever still sounds.
  void NoteOn(int note, float velocity, bool glide = false, bool retrigger = false);
  void NoteOff(int note);
  void ReleaseAll();
  void Silence();
  void Bend(float semitones) { bend_semitones_ = semitones; }
  // From 0 to 1.
  void Wheel(float amount) { wheel_ = amount; }
  // Call as each block starts, for an LFO that keeps to the song.
  void Follow(const audio::Song& song, int lfo_sync) { lfo_.Follow(song, lfo_sync); }

  // The next sample, always within +/- 1.
  float Next(const Patch& patch);
  bool idle() const { return envelope_.idle(); }

  // Where the LFO is in its cycle, 0..1. It runs whether or not a note plays.
  float lfo_phase() const { return lfo_.phase(); }

 private:
  void GlideTo(int note);
  // What is left of the note a new one cut off. Over in 2 ms: long enough not to click.
  float Fade();

  float sample_rate_ = 44100.0f;
  float noise_gain_ = audio::WhiteGain(sample_rate_);
  float smoothing_ = 1.0f;

  audio::NoteStack held_;
  float pitch_ = 69.0f;   // MIDI note number.
  bool pitched_ = false;  // Whether a note has played, to glide from.
  float glide_ = 0.0f;    // Semitones still to go. Shrinks to nothing.
  float bend_semitones_ = 0.0f;
  float velocity_ = 0.0f;
  float wheel_ = 0.0f;

  audio::Unison oscillator_;
  audio::Oscillator sub_;
  audio::Random noise_;
  audio::Lfo lfo_;
  float last_ = 0.0f;       // What came out.
  float cut_ = 0.0f;        // And when a new note cut it off.
  float since_cut_ = 0.0f;  // In samples.
  bool snap_controls_ = true;
  audio::Smoothed tune_;
  audio::Smoothed detune_;
  audio::Smoothed cutoff_log2_;
  audio::Smoothed resonance_;
  audio::Smoothed key_track_;
  audio::Smoothed drive_gain_;
  audio::Smoothed pulse_width_;
  audio::Smoothed sub_level_;
  audio::Smoothed noise_level_;
  audio::Smoothed gain_;
  audio::Smoothed struck_;  // The velocity, as a source.
  audio::Smoothed wheel_now_;
  audio::Modulation<kSources, kRoutes> modulation_;
  audio::Filter filter_;
  audio::Drive drive_;
  audio::Envelope envelope_;
  audio::Envelope second_envelope_;
};

}  // namespace moono

#endif
