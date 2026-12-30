#ifndef DOMAINS_MEDIA_APPS_MOONO_PATCH_H
#define DOMAINS_MEDIA_APPS_MOONO_PATCH_H

#include <array>

#include "domains/media/libs/audio/dsp/envelope.h"
#include "domains/media/libs/audio/dsp/filter.h"
#include "domains/media/libs/audio/dsp/lfo.h"
#include "domains/media/libs/audio/dsp/oscillator.h"
#include "domains/media/libs/audio/routing/routing.h"

// What a Moono sound is made of, and what can move what.
namespace moono {

using audio::FilterSlope;
using audio::FilterType;
using audio::LfoShape;
using audio::Wave;

// How far one source moves each control it can reach, at full swing. Zero is
// not routed, and a negative depth moves the other way.
struct Depths {
  float tune_semitones = 0.0f;
  float pulse_width = 0.0f;
  float cutoff_octaves = 0.0f;
  float resonance = 0.0f;
  float level_db = 0.0f;
  float sub_level = 0.0f;
  float noise_level = 0.0f;

  bool operator==(const Depths&) const = default;
};

// Everything a player can set, in the units the engine uses.
struct Patch {
  Wave wave = Wave::kSaw;
  float tune_semitones = 0.0f;
  float pulse_width = 0.7f;      // The high part of the cycle, 0.5..0.95.
  int unison = 1;                // Copies of the main oscillator, up to Unison::kMost.
  float detune_cents = 15.0f;    // How far the outermost are from the note, each way.
  Wave sub_wave = Wave::kPulse;  // Always even.
  int sub_octave = 1;            // How many below the main oscillator.
  float sub_level = 0.0f;        // 0..1, as loud as the main oscillator.
  float noise_level = 0.0f;      // 0..1, as loud as the main oscillator.
  float glide_s = 0.0f;
  bool glide_always = false;  // Between separate notes too.
  FilterType filter_type = FilterType::kLowPass;
  FilterSlope filter_slope = FilterSlope::k12;
  float cutoff_hz = 1200.0f;
  float resonance = 0.25f;  // 0..1
  float key_track = 0.0f;   // How much of the note's pitch the cutoff follows, 0..1.
  float drive_db = 0.0f;    // Into the soft clipping after the filter.
  float attack_s = 0.005f;  // The first envelope, which always shapes the loudness.
  float decay_s = 0.3f;
  float sustain = 0.6f;  // 0..1
  float release_s = 0.2f;
  audio::Envelope::Settings second{
      .attack_s = 0.005f, .decay_s = 0.3f, .sustain = 0.0f, .release_s = 0.2f};
  bool retrigger = false;  // Whether every key pressed starts the sound afresh.
  float level = 0.5f;      // Linear gain, 0..1.
  float lfo_hz = 0.6f;
  LfoShape lfo_shape = LfoShape::kTriangle;
  int lfo_sync = 0;  // Which of kNoteLengths it lasts, or 0 for lfo_hz.
  // The LFO swings each way from where a control is set. The rest move it one way.
  Depths lfo{.pulse_width = 0.2f};
  Depths envelope{.cutoff_octaves = 2.0f};
  Depths second_envelope{};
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
inline constexpr char kSubShape[] = "sub_shape";
inline constexpr char kSubOctave[] = "sub_octave";
inline constexpr char kSubLevel[] = "sub_level";
inline constexpr char kNoiseLevel[] = "noise_level";
inline constexpr char kGlide[] = "glide";
inline constexpr char kGlideMode[] = "glide_mode";
inline constexpr char kFilterType[] = "filter_type";
inline constexpr char kFilterSlope[] = "filter_slope";
inline constexpr char kCutoff[] = "cutoff";
inline constexpr char kResonance[] = "resonance";
inline constexpr char kKeyTrack[] = "filter_key_track";
inline constexpr char kDrive[] = "filter_drive";
inline constexpr char kAttack[] = "attack";
inline constexpr char kDecay[] = "decay";
inline constexpr char kSustain[] = "sustain";
inline constexpr char kRelease[] = "release";
inline constexpr char kSecondAttack[] = "attack_2";
inline constexpr char kSecondDecay[] = "decay_2";
inline constexpr char kSecondSustain[] = "sustain_2";
inline constexpr char kSecondRelease[] = "release_2";
inline constexpr char kRetrigger[] = "retrigger";
inline constexpr char kLevel[] = "level";
inline constexpr char kRate[] = "rate";
inline constexpr char kShape[] = "shape";
inline constexpr char kSync[] = "sync";
}  // namespace id

using Source = audio::Source<Patch, Depths>;
inline constexpr Source kLfo{"LFO", &Patch::lfo, 0};
inline constexpr Source kEnvelope{"Envelope 1", &Patch::envelope, 1};
inline constexpr Source kSecondEnvelope{"Envelope 2", &Patch::second_envelope, 2, 7};
// What the player's hands do.
inline constexpr Source kVelocity{"Velocity", &Patch::by_velocity, 3, 10};
inline constexpr Source kWheel{"Mod Wheel", &Patch::by_wheel, 4, 10};
inline constexpr std::array kSources{kLfo, kEnvelope, kSecondEnvelope, kVelocity, kWheel};

using Route = audio::Route<Depths, kSources.size()>;
inline constexpr std::array<Route, 7> kRoutes{{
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
    {id::kSubLevel,
     "Sub Level",
     &Depths::sub_level,
     1.0f,
     {"lfo_sub_level", "envelope_sub_level", "envelope_2_sub_level", "velocity_sub_level",
      "wheel_sub_level"},
     {0.2f, 0.5f, 0.5f, 0.5f, 0.5f},
     2},
    {id::kNoiseLevel,
     "Noise Level",
     &Depths::noise_level,
     1.0f,
     {"lfo_noise_level", "envelope_noise_level", "envelope_2_noise_level", "velocity_noise_level",
      "wheel_noise_level"},
     {0.2f, 0.5f, 0.5f, 0.5f, 0.5f},
     9},
}};

}  // namespace moono

#endif
