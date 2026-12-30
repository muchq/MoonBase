#ifndef DOMAINS_MEDIA_APPS_MAGPIE_PATCH_H
#define DOMAINS_MEDIA_APPS_MAGPIE_PATCH_H

#include <array>

#include "domains/media/libs/audio/dsp/envelope.h"
#include "domains/media/libs/audio/dsp/filter.h"
#include "domains/media/libs/audio/routing/routing.h"

// What a Magpie sound is made of, besides its recording, and what can move what.
namespace magpie {

using audio::FilterType;

// How far one source moves each control it can reach, at full swing. Zero is
// not routed, and a negative depth moves the other way.
struct Depths {
  float tune_semitones = 0.0f;
  float cutoff_octaves = 0.0f;
  float resonance = 0.0f;
  float level_db = 0.0f;

  bool operator==(const Depths&) const = default;
};

// What happens to all the notes together, after they are mixed.
struct EffectSettings {
  float echo = 0.0f;  // How loud it is, beside the notes, 0..1.
  float echo_time_s = 0.3f;
  float echo_feedback = 0.4f;
  float reverb = 0.0f;  // The same, of the notes and their echoes.
  float reverb_size_m = 12.0f;
  float reverb_decay_s = 2.5f;

  bool operator==(const EffectSettings&) const = default;
};

// Everything a player can set, in the units the engine uses.
struct Patch {
  float tune_semitones = 0.0f;  // At 0, middle C plays the recording as it is.
  float start = 0.0f;           // Where in the recording a note begins, 0..1.
  float end = 1.0f;             // And where it stops, or goes back.
  bool loop = false;
  float loop_start = 0.25f;  // Where it goes back to.
  FilterType filter_type = FilterType::kLowPass;
  float cutoff_hz = 20000.0f;
  float resonance = 0.0f;  // 0..1
  float drive_db = 0.0f;   // At 0, none.
  audio::Envelope::Settings envelope{
      .attack_s = 0.001f, .decay_s = 0.6f, .sustain = 1.0f, .release_s = 0.3f};
  float level = 0.7f;     // Linear gain, 0..1.
  float velocity = 0.7f;  // How much softer a soft note is, 0..1.
  EffectSettings effects;
  Depths by_envelope;
  Depths by_velocity;
  Depths by_wheel;

  bool operator==(const Patch&) const = default;
};

// Hosts store these IDs in saved sessions and automation: never change one.
namespace id {
inline constexpr char kTune[] = "tune";
inline constexpr char kStart[] = "start";
inline constexpr char kEnd[] = "end";
inline constexpr char kLoop[] = "loop";
inline constexpr char kLoopStart[] = "loop_start";
inline constexpr char kFilterType[] = "filter_type";
inline constexpr char kCutoff[] = "cutoff";
inline constexpr char kResonance[] = "resonance";
inline constexpr char kDrive[] = "drive";
inline constexpr char kAttack[] = "attack";
inline constexpr char kDecay[] = "decay";
inline constexpr char kSustain[] = "sustain";
inline constexpr char kRelease[] = "release";
inline constexpr char kLevel[] = "level";
inline constexpr char kVelocity[] = "velocity";
inline constexpr char kEcho[] = "echo";
inline constexpr char kEchoSync[] = "echo_sync";
inline constexpr char kEchoTime[] = "echo_time";
inline constexpr char kEchoFeedback[] = "echo_feedback";
inline constexpr char kReverb[] = "reverb";
inline constexpr char kReverbSize[] = "reverb_size";
inline constexpr char kReverbDecay[] = "reverb_decay";
}  // namespace id

// These say something of the recording, not of what is done to it, so they stay with it.
inline constexpr std::array kOfTheRecording{id::kTune, id::kStart, id::kEnd, id::kLoopStart};

using Source = audio::Source<Patch, Depths>;
inline constexpr Source kEnvelope{"Envelope", &Patch::by_envelope, 0};
// What the player's hands do. The wheel is the same for every note.
inline constexpr Source kVelocity{"Velocity", &Patch::by_velocity, 1};
inline constexpr Source kWheel{"Mod Wheel", &Patch::by_wheel, 2};
inline constexpr std::array kSources{kEnvelope, kVelocity, kWheel};

using Route = audio::Route<Depths, kSources.size()>;
inline constexpr std::array<Route, 4> kRoutes{{
    {id::kTune,
     "Tune",
     &Depths::tune_semitones,
     24.0f,
     {"envelope_tune", "velocity_tune", "wheel_tune"},
     {12.0f, 0.15f, 12.0f}},
    {id::kCutoff,
     "Cutoff",
     &Depths::cutoff_octaves,
     9.96578f,  // 20 Hz to 20 kHz.
     {"envelope_cutoff", "velocity_cutoff", "wheel_cutoff"},
     {2.0f, 2.0f, 2.0f}},
    {id::kResonance,
     "Resonance",
     &Depths::resonance,
     1.0f,
     {"envelope_resonance", "velocity_resonance", "wheel_resonance"},
     {0.3f, 0.3f, 0.3f}},
    {id::kLevel,
     "Level",
     &Depths::level_db,
     60.0f,
     {"envelope_level", "velocity_level", "wheel_level"},
     {3.0f, 6.0f, 6.0f}},
}};

}  // namespace magpie

#endif
