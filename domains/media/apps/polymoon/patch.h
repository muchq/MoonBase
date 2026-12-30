#ifndef DOMAINS_MEDIA_APPS_POLYMOON_PATCH_H
#define DOMAINS_MEDIA_APPS_POLYMOON_PATCH_H

#include <array>

#include "domains/media/libs/audio/dsp/filter.h"
#include "domains/media/libs/audio/dsp/lfo.h"
#include "domains/media/libs/audio/dsp/oscillator.h"
#include "domains/media/libs/audio/routing/routing.h"

// What a Polymoon sound is made of, and what can move what.
namespace polymoon {

using audio::FilterSlope;
using audio::FilterType;
using audio::LfoShape;
using audio::Wave;

// How far one source moves each control it can reach, at full swing. Zero is
// not routed, and a negative depth moves the other way.
struct Depths {
  float tune_semitones = 0.0f;
  float pulse_width = 0.0f;
  float first_level = 0.0f;
  float interval_semitones = 0.0f;
  float second_level = 0.0f;
  float noise_level = 0.0f;
  float cutoff_octaves = 0.0f;
  float resonance = 0.0f;
  float level_db = 0.0f;
  float spread = 0.0f;
  float stereo = 0.0f;

  bool operator==(const Depths&) const = default;
};

struct Contour {
  float attack_s = 0.005f;
  float decay_s = 0.6f;
  float sustain = 0.6f;  // 0..1
  float release_s = 0.4f;

  bool operator==(const Contour&) const = default;
};

// Everything a player can set, in the units the engine uses.
struct Patch {
  Wave wave = Wave::kSaw;
  float tune_semitones = 0.0f;  // Of both oscillators.
  float pulse_width = 0.7f;     // Of both. The high part of the cycle, 0.5..0.95.
  int unison = 1;               // Copies of each, up to Unison::kMost.
  float detune_cents = 15.0f;   // How far the outermost are from the note, each way.
  float first_level = 1.0f;     // 0..1
  Wave second_wave = Wave::kSaw;
  float interval_semitones = 0.08f;  // From the first oscillator to the second.
  float second_level = 0.7f;         // 0..1
  float noise_level = 0.0f;          // 0..1, as loud as one oscillator.
  float glide_s = 0.0f;              // From the last note struck.
  FilterType filter_type = FilterType::kLowPass;
  FilterSlope filter_slope = FilterSlope::k12;
  float cutoff_hz = 1500.0f;
  float resonance = 0.15f;  // 0..1
  float key_track = 0.5f;   // How much of its pitch each note adds to the cutoff, 0..1.
  float drive_db = 0.0f;    // Into the soft clipping after each note's filter.
  float level = 0.5f;       // Linear gain, 0..1.
  float spread = 0.5f;      // How far apart the notes of a chord are, left to right, 0..1.
  float stereo = 0.0f;      // How far apart one note's two oscillators are, 0..1.
  float velocity = 0.7f;    // How much softer a soft note is, 0..1.
  float lfo_hz = 0.6f;
  LfoShape lfo_shape = LfoShape::kTriangle;
  int lfo_sync = 0;        // Which of kNoteLengths it lasts, or 0 for lfo_hz.
  bool retrigger = false;  // Whether every key struck starts its voice afresh.
  Contour loudness;        // The first envelope, which always shapes the loudness.
  Contour second;
  // The LFO swings each way from where a control is set. The rest move it one way.
  Depths lfo;
  Depths envelope;
  Depths second_envelope{.cutoff_octaves = 1.5f};
  Depths by_velocity{};
  Depths by_wheel{};

  bool operator==(const Patch&) const = default;
};

// Hosts store these IDs in saved sessions and automation: never change one.
namespace id {
inline constexpr char kWave[] = "wave";
inline constexpr char kTune[] = "tune";
inline constexpr char kWidth[] = "width";
inline constexpr char kUnison[] = "unison";
inline constexpr char kDetune[] = "detune";
inline constexpr char kFirstLevel[] = "level_1";
inline constexpr char kSecondWave[] = "wave_2";
inline constexpr char kInterval[] = "interval";
inline constexpr char kSecondLevel[] = "level_2";
inline constexpr char kNoiseLevel[] = "noise_level";
inline constexpr char kGlide[] = "glide";
inline constexpr char kFilterType[] = "filter_type";
inline constexpr char kFilterSlope[] = "filter_slope";
inline constexpr char kCutoff[] = "cutoff";
inline constexpr char kResonance[] = "resonance";
inline constexpr char kKeyTrack[] = "filter_key_track";
inline constexpr char kDrive[] = "filter_drive";
inline constexpr char kLevel[] = "level";
inline constexpr char kSpread[] = "spread";
inline constexpr char kStereo[] = "stereo";
inline constexpr char kRate[] = "rate";
inline constexpr char kShape[] = "shape";
inline constexpr char kSync[] = "sync";
inline constexpr char kAttack[] = "attack";
inline constexpr char kDecay[] = "decay";
inline constexpr char kSustain[] = "sustain";
inline constexpr char kRelease[] = "release";
inline constexpr char kVelocity[] = "velocity";
inline constexpr char kRetrigger[] = "retrigger";
inline constexpr char kSecondAttack[] = "attack_2";
inline constexpr char kSecondDecay[] = "decay_2";
inline constexpr char kSecondSustain[] = "sustain_2";
inline constexpr char kSecondRelease[] = "release_2";
}  // namespace id

// The notes share the LFO. Each has envelopes of its own.
using Source = audio::Source<Patch, Depths>;
inline constexpr Source kLfo{"LFO", &Patch::lfo, 0};
inline constexpr Source kEnvelope{"Envelope 1", &Patch::envelope, 1};
inline constexpr Source kSecondEnvelope{"Envelope 2", &Patch::second_envelope, 2};
// What the player's hands do. The wheel is the same for every note.
inline constexpr Source kVelocity{"Velocity", &Patch::by_velocity, 3, 7};
inline constexpr Source kWheel{"Mod Wheel", &Patch::by_wheel, 4, 7};
inline constexpr std::array kSources{kLfo, kEnvelope, kSecondEnvelope, kVelocity, kWheel};

using Route = audio::Route<Depths, kSources.size()>;
inline constexpr std::array<Route, 11> kRoutes{{
    {id::kTune,
     "Tune",
     &Depths::tune_semitones,
     24.0f,
     {"lfo_tune", "envelope_tune", "envelope_2_tune", "velocity_tune", "wheel_tune"},
     {0.15f, 12.0f, 12.0f, 0.15f, 12.0f}},
    {id::kWidth,
     "Pulse Width",
     &Depths::pulse_width,
     0.45f,
     {"lfo_width", "envelope_width", "envelope_2_width", "velocity_width", "wheel_width"},
     {0.2f, 0.25f, 0.25f, 0.25f, 0.25f}},
    {id::kFirstLevel,
     "Osc 1 Level",
     &Depths::first_level,
     1.0f,
     {"lfo_level_1", "envelope_level_1", "envelope_2_level_1", "velocity_level_1", "wheel_level_1"},
     {0.2f, 0.5f, 0.5f, 0.5f, 0.5f}},
    {id::kInterval,
     "Osc 2 Interval",
     &Depths::interval_semitones,
     24.0f,
     {"lfo_interval", "envelope_interval", "envelope_2_interval", "velocity_interval",
      "wheel_interval"},
     {0.1f, 7.0f, 7.0f, 0.1f, 7.0f}},
    {id::kSecondLevel,
     "Osc 2 Level",
     &Depths::second_level,
     1.0f,
     {"lfo_level_2", "envelope_level_2", "envelope_2_level_2", "velocity_level_2", "wheel_level_2"},
     {0.2f, 0.5f, 0.5f, 0.5f, 0.5f}},
    {id::kCutoff,
     "Cutoff",
     &Depths::cutoff_octaves,
     9.96578f,  // 20 Hz to 20 kHz.
     {"lfo_cutoff", "envelope_cutoff", "envelope_2_cutoff", "velocity_cutoff", "wheel_cutoff"},
     {1.0f, 2.0f, 2.0f, 2.0f, 2.0f}},
    {id::kResonance,
     "Resonance",
     &Depths::resonance,
     1.0f,
     {"lfo_resonance", "envelope_resonance", "envelope_2_resonance", "velocity_resonance",
      "wheel_resonance"},
     {0.2f, 0.3f, 0.3f, 0.3f, 0.3f}},
    {id::kLevel,
     "Level",
     &Depths::level_db,
     60.0f,
     {"lfo_level", "envelope_level", "envelope_2_level", "velocity_level", "wheel_level"},
     {3.0f, 3.0f, 3.0f, 6.0f, 6.0f}},
    {id::kSpread,
     "Spread",
     &Depths::spread,
     1.0f,
     {"lfo_spread", "envelope_spread", "envelope_2_spread", "velocity_spread", "wheel_spread"},
     {0.3f, 0.5f, 0.5f, 0.5f, 0.5f}},
    {id::kStereo,
     "Stereo",
     &Depths::stereo,
     1.0f,
     {"lfo_stereo", "envelope_stereo", "envelope_2_stereo", "velocity_stereo", "wheel_stereo"},
     {0.3f, 0.5f, 0.5f, 0.5f, 0.5f},
     2},
    {id::kNoiseLevel,
     "Noise Level",
     &Depths::noise_level,
     1.0f,
     {"lfo_noise_level", "envelope_noise_level", "envelope_2_noise_level", "velocity_noise_level",
      "wheel_noise_level"},
     {0.2f, 0.5f, 0.5f, 0.5f, 0.5f},
     6},
}};

}  // namespace polymoon

#endif
