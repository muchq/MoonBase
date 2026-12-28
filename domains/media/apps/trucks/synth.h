#ifndef DOMAINS_MEDIA_APPS_TRUCKS_SYNTH_H
#define DOMAINS_MEDIA_APPS_TRUCKS_SYNTH_H

#include <array>
#include <cstdint>
#include <optional>

#include "domains/media/apps/trucks/burst.h"
#include "domains/media/apps/trucks/patch.h"
#include "domains/media/apps/trucks/shell.h"
#include "domains/media/apps/trucks/sources.h"
#include "domains/media/libs/audio/dsp/distortion.h"
#include "domains/media/libs/audio/dsp/filter.h"
#include "domains/media/libs/audio/dsp/lfo.h"
#include "domains/media/libs/audio/dsp/smoothing.h"
#include "domains/media/libs/audio/dsp/song.h"
#include "domains/media/libs/audio/dsp/stereo.h"
#include "domains/media/libs/audio/dsp/voices.h"
#include "domains/media/libs/audio/routing/routing.h"

// The synth engine. No JUCE, no allocation and no locks, so any of it can run on
// the audio thread.
namespace trucks {

using audio::Frame;

inline constexpr float kDeepestDrive = 36.0f;  // In dB.

// Whether a layer can be, as its level is turned or moved up from nothing.
bool Heard(const Patch& patch, size_t layer);
// How long a hit sounds, at the most: until it is 60 dB down, whatever moves it and on
// whatever key.
float Length(const Patch& patch);

// How high each source is: the envelope and velocity from 0 to 1, the LFO from -1.
using Levels = audio::Modulation<kSources, kRoutes>::Levels;

// The knobs, moving smoothly, for every voice to read.
struct Controls {
  // What the knobs stand at, in the units that add up with the depths. All floats.
  struct Values {
    std::array<float, kLayers> level;
    std::array<float, kFiltered> cutoff_log2, resonance;
    float grain_log2, colour;
    float metal_semitones;
    float boom_log2, drop_semitones;
    float shell_log2, ring_log2, shell_mix;
    float drive_db, width, gain;
    float tune, key_track, velocity;
  };

  void Snap(const Patch& patch);
  void Follow(const Patch& patch, float coefficient);

  Values now{};
  audio::Modulation<kSources, kRoutes> depths;
};

// What those and the sources come to for one voice, in the units its parts take. All floats.
struct Moves {
  std::array<float, kLayers> gain, stretch;
  std::array<float, kFiltered> pitch, resonance;
  float grain_hz, colour, metal_ratio;
  float boom_log2, drop;
  float middle, apart;  // How much of each there is on the left.
  float mix, shell_hz, ring_s;
  float push, driven;
  float level;
};

// One hit. It plays out in full, unless its patch chokes it. What it is made of and its
// envelopes stay as they were when it was struck.
class Voice {
 public:
  // One still sounding rings on under the new hit. Hits don't slide or spread, so the
  // last two mean nothing here.
  void Start(int note, float velocity, float from, float place);
  void Release();
  void Silence();
  // Call as each block starts, for an LFO of its own.
  void Follow(const audio::Song& song, int length);
  // `lfo` is everyone's, and `swing` how high it is. A hit that starts the LFO takes a copy
  // of it, for the others to keep theirs.
  // Working out how far everything has moved is slow, so it does that when `left` is all of
  // `every`, and glides there over the `left` samples until the next time.
  Frame Next(const Patch& patch, const Controls& controls, audio::Lfo& lfo, float swing,
             float bend_semitones, float sample_rate, float smoothing, Random& random, int left,
             int every);

  int note() const { return note_; }
  bool held() const { return held_; }
  bool idle() const { return !sounding_; }
  float seconds() const { return seconds_; }  // Since it was struck.
  // How much longer it sounds, at the most. The knobs may have moved since it was struck.
  float Remaining(const Patch& patch) const;

 private:
  struct Side {
    std::array<audio::Filter, kFiltered> filters;
    Shell shell;
    audio::Saturator drive;
  };
  void Strike(const Patch& patch, audio::Lfo& lfo, Random& random);
  // The layers that can be heard, or whose filters still ring from when they could.
  std::array<bool, kLayers> Sounding(const Patch& patch) const;
  Moves Aim(const Controls& controls, const Levels& levels, float bend_semitones,
            float sample_rate) const;

  int note_ = 0;
  bool held_ = false;
  bool sounding_ = false;
  bool struck_ = false;  // Since the last sample.
  bool fresh_ = true;    // From silence.
  bool choke_ = false;
  float open_ = 1.0f;  // Closes when it is choked.
  float velocity_ = 0.0f;
  // Struck again while it sounds, it gets to the new hit's velocity and LFO smoothly.
  audio::Smoothed velocity_now_;
  std::optional<audio::Lfo> lfo_;  // One that started with it.
  audio::LfoRun run_ = audio::LfoRun::kFree;
  float swing_ = 0.0f;
  float behind_ = 0.0f;
  float seconds_ = 0.0f;
  Moves now_{}, to_{}, step_{};
  // As of when it last worked those out.
  std::array<bool, kLayers> heard_{};
  bool rings_ = false;
  bool boomed_ = false;                      // Since silence. It may have built up in the shell.
  float lowest_ = 20000.0f;                  // Of the cutoffs, in Hz.
  float fade_ = 0.0f;                        // For loud_.
  float loud_ = 0.0f;                        // About how loud it is, to tell when it has rung out.
  std::array<float, kFiltered> filtered_{};  // The same of each filter alone.
  float since_ = 0.0f;                       // The last of its envelopes was over.

  Metal metal_ = Metal::k808;
  Material material_ = Material::kDrum;
  std::array<Burst, kLayers> bursts_;
  Burst spare_;
  Grains grains_;
  Cluster cluster_;
  double phase_ = 0.0;  // Of the boom, in cycles.
  std::array<Side, 2> sides_;
  bool wide_ = false;  // If not, the first does for both.
};

class Synth {
 public:
  static constexpr int kVoices = 8;

  void Prepare(float sample_rate);
  void NoteOn(int note, float velocity);
  void NoteOff(int note) { voices_.NoteOff(note); }
  void ReleaseAll() { voices_.ReleaseAll(); }
  void Silence();
  void Bend(float semitones) { bend_semitones_ = semitones; }
  // Call as each block starts, for an LFO that keeps to the song.
  void Follow(const audio::Song& song, const Patch& patch) {
    lfo_.Follow(song, patch.swing.sync, patch.swing.run);
    voices_.Each([&](Voice& voice) { voice.Follow(song, patch.swing.sync); });
  }

  // The next sample, always within +/- 1 on each side.
  Frame Next(const Patch& patch);

  std::uint32_t sounding() const { return voices_.sounding(); }
  // How much longer the hits sound, at the most.
  float Remaining(const Patch& patch);
  // The last hit struck.
  const Voice& newest() const { return voices_.newest(); }

 private:
  audio::Voices<Voice, kVoices> voices_;
  float bend_semitones_ = 0.0f;
  float sample_rate_ = 44100.0f;
  float smoothing_ = 1.0f;
  Random random_;
  audio::Lfo lfo_;
  int every_ = 1, left_ = 0;  // Samples between moves, and until the next.
  float follow_ = 1.0f;       // smoothing_, for as many.
  bool quiet_ = true;         // Whether the last sample had no hits in it.
  Controls controls_;
};

}  // namespace trucks

#endif
