#ifndef DOMAINS_MEDIA_APPS_MAGPIE_SYNTH_H
#define DOMAINS_MEDIA_APPS_MAGPIE_SYNTH_H

#include <array>
#include <cstddef>

#include "domains/media/apps/magpie/effects.h"
#include "domains/media/apps/magpie/patch.h"
#include "domains/media/apps/magpie/recording.h"
#include "domains/media/libs/audio/dsp/drive.h"
#include "domains/media/libs/audio/dsp/envelope.h"
#include "domains/media/libs/audio/dsp/filter.h"
#include "domains/media/libs/audio/dsp/smoothing.h"
#include "domains/media/libs/audio/dsp/stereo.h"
#include "domains/media/libs/audio/dsp/voices.h"
#include "domains/media/libs/audio/routing/routing.h"

// The sampler's engine. No JUCE, no allocation and no locks, so any of it can run on
// the audio thread.
namespace magpie {

using audio::Frame;

// The stretch of a recording that a patch plays, in its samples.
struct Stretch {
  Stretch(const Patch& patch, const Recording& recording);

  double start, end;
  // Where it goes back to from the end, or nowhere. For the last `fade` samples before the end, it
  // fades into what comes before that place, so that going back doesn't click.
  double loop_start, fade;
  bool loops;

  // How much of what is heard there is from before the loop, 0..1.
  float Fading(double position) const {
    if (!loops || end - position >= fade) return 0.0f;
    return static_cast<float>(1.0 - (end - position) / fade);
  }
  bool operator==(const Stretch&) const = default;
};

// The knobs, moving smoothly, for every voice to read.
struct Controls {
  struct Values {
    float tune, cutoff_log2, resonance, drive_gain, driven, level, velocity;
  };

  // Where the patch has them.
  static Values Targets(const Patch& patch);
  void Snap(const Patch& patch, const Values& to);
  void Follow(const Patch& patch, const Values& to, float coefficient);

  Values now{};
  audio::Modulation<kSources, kRoutes> depths;
};

// What every voice plays by, the same for all of them.
struct Shared {
  const Recording& recording;
  const Stretch& stretch;
  float wheel, bend_semitones, sample_rate, smoothing;
};

// One note: the recording at its pitch, a filter, a drive and an envelope.
class Voice {
 public:
  void Start(int note, float velocity, float from, float place);
  void Release();
  void Silence();
  // Silences it, but fades what it played under its next note.
  void Drop();
  // The markers were moved while it plays.
  void Follow(const Stretch& from, const Stretch& to);
  Frame Next(const Patch& patch, const Controls& controls, const Shared& shared);

  int note() const { return note_; }
  bool held() const { return held_; }
  bool idle() const { return envelope_.idle() && tail_.left <= 0.0f; }
  // Where in the recording it is, in samples, or below 0 if it isn't.
  double position() const { return envelope_.idle() ? -1.0 : position_; }

 private:
  // The recording where it has got to, and on to the next place. At its end the note is dropped.
  Frame Read(const Shared& shared, double step);

  int note_ = 0;
  bool held_ = false;
  bool fresh_ = false;     // Its first sample is still to come.
  bool jumps_ = false;     // The next one has nothing to do with the last.
  double position_ = 0.0;  // In the recording's samples.
  float velocity_ = 0.0f;
  std::array<audio::Filter, 2> filters_;
  std::array<audio::Drive, 2> drives_;
  audio::Envelope envelope_;
  // Sound that goes on from a value, and is gone in moments.
  struct Fade {
    void Start(Frame from) { *this = {from, 1.0f}; }
    Frame Under(Frame sound, float sample_rate);

    Frame from{};
    float left = 0.0f;  // Of it, 1 down to 0.
  };
  Frame last_, read_;  // What it played last, and what it read for that.
  Fade tail_;          // Of the note dropped for this one.
  Fade seam_;          // Of where it was in the recording, before a marker was moved.
};

class Synth {
 public:
  static constexpr int kVoices = 8;

  void Prepare(float sample_rate);
  // Notes from the one before fade out at once. It has to last until the next call.
  void Use(const Recording& recording);
  void NoteOn(int note, float velocity) { voices_.Retrigger(note, velocity); }
  void NoteOff(int note) { voices_.NoteOff(note); }
  void ReleaseAll() { voices_.ReleaseAll(); }
  void Silence();
  void Bend(float semitones) { bend_semitones_ = semitones; }
  // From 0 to 1.
  void Wheel(float amount) { wheel_ = amount; }

  // Always within +/- 1 on each side.
  void Render(const Patch& patch, float* left, float* right, int samples);

  // Where the last note struck is in the recording, 0..1, or below 0 once it is over.
  float place() const;
  // How long ago the echo now came in: see Effects.
  float echo_behind_s() const { return effects_.behind_s(); }

 private:
  Frame Mix(const Patch& patch, const Controls::Values& to);

  const Recording nothing_{Samples{}};
  const Recording* recording_ = &nothing_;
  Stretch stretch_{Patch{}, nothing_};
  audio::Voices<Voice, kVoices> voices_;
  Effects effects_;
  Controls controls_;
  float bend_semitones_ = 0.0f;
  float wheel_ = 0.0f;
  audio::Smoothed wheel_now_;
  float sample_rate_ = 48000.0f;
  float smoothing_ = 1.0f;
  bool quiet_ = true;      // Whether the last sample had no notes in it.
  EffectSettings turned_;  // What the effects were at.
  double since_ = 0.0;     // Samples since it had, or since they were turned.
  bool ringing_ = false;   // Whether the effects may still have something to say.
};

}  // namespace magpie

#endif
