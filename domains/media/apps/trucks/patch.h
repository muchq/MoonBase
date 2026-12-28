#ifndef DOMAINS_MEDIA_APPS_TRUCKS_PATCH_H
#define DOMAINS_MEDIA_APPS_TRUCKS_PATCH_H

#include <array>
#include <cstddef>

#include "domains/media/apps/trucks/burst.h"
#include "domains/media/apps/trucks/shell.h"
#include "domains/media/apps/trucks/sources.h"
#include "domains/media/libs/audio/dsp/filter.h"
#include "domains/media/libs/audio/dsp/lfo.h"
#include "domains/media/libs/audio/routing/routing.h"

// What a Trucks sound is made of, and what can move what.
namespace trucks {

// Each has an envelope and a level. All but the boom have a filter.
enum Layer : size_t { kNoise, kMetal, kBoom };
inline constexpr size_t kLayers = 3;
inline constexpr size_t kFiltered = 2;
inline constexpr std::array<const char *, kLayers> kLayerNames{"Noise", "Metal", "Boom"};

struct Swing {
  float hz = 6.0f;
  audio::LfoShape shape = audio::LfoShape::kTriangle;
  int sync = 0;  // Which of kNoteLengths it lasts, or 0 for hz.
  audio::LfoRun run = audio::LfoRun::kFree;

  bool operator==(const Swing &) const = default;
};

// How far a source moves each control it can reach, when it is all the way up. Zero is not
// routed, and a negative depth moves the other way.
struct Depths {
  float grain_octaves = 0.0f;
  float colour = 0.0f;
  float noise_cutoff_octaves = 0.0f;
  float noise_resonance = 0.0f;
  float noise_level = 0.0f;
  float noise_decay_octaves = 0.0f;
  float metal_semitones = 0.0f;
  float metal_cutoff_octaves = 0.0f;
  float metal_resonance = 0.0f;
  float metal_level = 0.0f;
  float metal_decay_octaves = 0.0f;
  float boom_octaves = 0.0f;
  float drop_semitones = 0.0f;
  float boom_level = 0.0f;
  float boom_decay_octaves = 0.0f;
  float shell_octaves = 0.0f;
  float ring_octaves = 0.0f;
  float shell_mix = 0.0f;
  float drive_db = 0.0f;
  float width = 0.0f;
  float level_db = 0.0f;
  float tune_semitones = 0.0f;

  bool operator==(const Depths &) const = default;
};

// Everything a player can set, in the units the engine uses. It starts as a hat.
struct Patch {
  std::array<Contour, kLayers> contours{{{}, {}, {.decay_s = 0.4f}}};
  std::array<float, kLayers> levels{0.35f, 0.7f, 0.0f};  // 0..1
  std::array<audio::FilterSettings, kFiltered> filters{{
      {audio::FilterType::kHighPass, audio::FilterSlope::k24, 7100.0f, 0.2f},
      {audio::FilterType::kHighPass, audio::FilterSlope::k24, 7100.0f, 0.3f},
  }};

  float grain_hz = kSolid;
  float colour = 0.0f;

  Metal metal = Metal::k808;
  float metal_semitones = 0.0f;

  // A sine that starts `drop_semitones` above `boom_hz` and falls to it.
  float boom_hz = 60.0f;
  float drop_semitones = 24.0f;
  float drop_s = 0.08f;

  Material material = Material::kDrum;
  float shell_hz = 200.0f;
  float ring_s = 0.4f;
  float shell_mix = 0.0f;  // 0..1, all shell.

  float drive_db = 0.0f;
  float width = 0.0f;  // 0..1
  float level = 0.5f;  // Linear gain, 0..1.

  // These move every pitch and cutoff together, as if it were a recording played faster.
  float tune_semitones = 0.0f;
  float key_track = 0.0f;  // How much of the way each key from middle C goes, 0..1.

  bool choke = false;     // Letting go of a key cuts its hit off.
  float velocity = 0.6f;  // How much softer a soft hit is, 0..1.

  Contour spare{.decay_s = 0.1f};
  Swing swing;
  Depths by_envelope, by_lfo, by_velocity;

  bool operator==(const Patch &) const = default;
};

// Hosts store these IDs in saved sessions and automation: never change one.
namespace id {
struct Contour {
  const char *attack, *hold, *decay, *curve, *hits, *gap, *bounce;
};
inline constexpr std::array<Contour, kLayers> kContour{{
    {"noise_attack", "noise_hold", "noise_decay", "noise_curve", "noise_hits", "noise_gap",
     "noise_bounce"},
    {"metal_attack", "metal_hold", "metal_decay", "metal_curve", "metal_hits", "metal_gap",
     "metal_bounce"},
    {"boom_attack", "boom_hold", "boom_decay", "boom_curve", "boom_hits", "boom_gap",
     "boom_bounce"},
}};
inline constexpr Contour kSpare{"envelope_attack", "envelope_hold", "envelope_decay",
                                "envelope_curve",  "envelope_hits", "envelope_gap",
                                "envelope_bounce"};
struct Filter {
  const char *type, *slope, *cutoff, *resonance;
};
inline constexpr std::array<Filter, kFiltered> kFilter{{
    {"noise_type", "noise_slope", "noise_cutoff", "noise_resonance"},
    {"metal_type", "metal_slope", "metal_cutoff", "metal_resonance"},
}};
inline constexpr std::array<const char *, kLayers> kLevels{"noise_level", "metal_level",
                                                           "boom_level"};
inline constexpr char kGrain[] = "noise_grain";
inline constexpr char kColour[] = "noise_colour";
inline constexpr char kMetal[] = "metal_kind";
inline constexpr char kMetalPitch[] = "metal_pitch";
inline constexpr char kBoomPitch[] = "boom_pitch";
inline constexpr char kDrop[] = "boom_drop";
inline constexpr char kDropTime[] = "boom_drop_time";
inline constexpr char kMaterial[] = "shell_material";
inline constexpr char kShellPitch[] = "shell_pitch";
inline constexpr char kRing[] = "shell_ring";
inline constexpr char kShellMix[] = "shell_mix";
inline constexpr char kDrive[] = "drive";
inline constexpr char kWidth[] = "width";
inline constexpr char kLevel[] = "level";
inline constexpr char kTune[] = "tune";
inline constexpr char kKeyTrack[] = "key_track";
inline constexpr char kChoke[] = "choke";
inline constexpr char kVelocity[] = "velocity";
inline constexpr char kShape[] = "shape";
inline constexpr char kSync[] = "sync";
inline constexpr char kRate[] = "rate";
inline constexpr char kRun[] = "run";
}  // namespace id

using Source = audio::Source<Patch, Depths>;
inline constexpr std::array kSources{Source{"Envelope", &Patch::by_envelope, 0},
                                     Source{"LFO", &Patch::by_lfo, 1},
                                     Source{"Velocity", &Patch::by_velocity, 2}};

using Route = audio::Route<Depths, kSources.size()>;
// clang-format off
inline constexpr std::array<Route, 22> kRoutes{{
    {id::kGrain, "Noise Grain", &Depths::grain_octaves, 14.0f,
     {"env_noise_grain", "lfo_noise_grain", "velocity_noise_grain"}, {2.0f, 1.0f, 2.0f}},
    {id::kColour, "Noise Colour", &Depths::colour, 2.0f,
     {"env_noise_colour", "lfo_noise_colour", "velocity_noise_colour"}, {0.5f, 0.3f, 0.5f}},
    {id::kFilter[kNoise].cutoff, "Noise Cutoff", &Depths::noise_cutoff_octaves, 10.0f,
     {"env_noise_cutoff", "lfo_noise_cutoff", "velocity_noise_cutoff"}, {2.0f, 1.0f, 1.0f}},
    {id::kFilter[kNoise].resonance, "Noise Resonance", &Depths::noise_resonance, 1.0f,
     {"env_noise_resonance", "lfo_noise_resonance", "velocity_noise_resonance"},
     {0.3f, 0.2f, 0.3f}},
    {id::kLevels[kNoise], "Noise Level", &Depths::noise_level, 1.0f,
     {"env_noise_level", "lfo_noise_level", "velocity_noise_level"}, {0.3f, 0.2f, 0.3f}},
    {id::kContour[kNoise].decay, "Noise Decay", &Depths::noise_decay_octaves, 12.0f,
     {"env_noise_decay", "lfo_noise_decay", "velocity_noise_decay"}, {1.0f, 0.5f, 1.0f}},
    {id::kMetalPitch, "Metal Pitch", &Depths::metal_semitones, 48.0f,
     {"env_metal_pitch", "lfo_metal_pitch", "velocity_metal_pitch"}, {12.0f, 1.0f, 2.0f}},
    {id::kFilter[kMetal].cutoff, "Metal Cutoff", &Depths::metal_cutoff_octaves, 10.0f,
     {"env_metal_cutoff", "lfo_metal_cutoff", "velocity_metal_cutoff"}, {2.0f, 1.0f, 1.0f}},
    {id::kFilter[kMetal].resonance, "Metal Resonance", &Depths::metal_resonance, 1.0f,
     {"env_metal_resonance", "lfo_metal_resonance", "velocity_metal_resonance"},
     {0.3f, 0.2f, 0.3f}},
    {id::kLevels[kMetal], "Metal Level", &Depths::metal_level, 1.0f,
     {"env_metal_level", "lfo_metal_level", "velocity_metal_level"}, {0.3f, 0.2f, 0.3f}},
    {id::kContour[kMetal].decay, "Metal Decay", &Depths::metal_decay_octaves, 12.0f,
     {"env_metal_decay", "lfo_metal_decay", "velocity_metal_decay"}, {1.0f, 0.5f, 1.0f}},
    {id::kBoomPitch, "Boom Pitch", &Depths::boom_octaves, 8.0f,
     {"env_boom_pitch", "lfo_boom_pitch", "velocity_boom_pitch"}, {1.0f, 0.2f, 0.2f}},
    {id::kDrop, "Boom Drop", &Depths::drop_semitones, 60.0f,
     {"env_boom_drop", "lfo_boom_drop", "velocity_boom_drop"}, {12.0f, 6.0f, 12.0f}},
    {id::kLevels[kBoom], "Boom Level", &Depths::boom_level, 1.0f,
     {"env_boom_level", "lfo_boom_level", "velocity_boom_level"}, {0.3f, 0.2f, 0.3f}},
    {id::kContour[kBoom].decay, "Boom Decay", &Depths::boom_decay_octaves, 12.0f,
     {"env_boom_decay", "lfo_boom_decay", "velocity_boom_decay"}, {1.0f, 0.5f, 1.0f}},
    {id::kShellPitch, "Shell Pitch", &Depths::shell_octaves, 7.0f,
     {"env_shell_pitch", "lfo_shell_pitch", "velocity_shell_pitch"}, {1.0f, 0.2f, 0.2f}},
    {id::kRing, "Shell Ring", &Depths::ring_octaves, 9.0f,
     {"env_shell_ring", "lfo_shell_ring", "velocity_shell_ring"}, {1.0f, 1.0f, 1.0f}},
    {id::kShellMix, "Shell Mix", &Depths::shell_mix, 1.0f,
     {"env_shell_mix", "lfo_shell_mix", "velocity_shell_mix"}, {0.3f, 0.2f, 0.3f}},
    {id::kDrive, "Drive", &Depths::drive_db, 36.0f,
     {"env_drive", "lfo_drive", "velocity_drive"}, {12.0f, 6.0f, 12.0f}},
    {id::kWidth, "Width", &Depths::width, 1.0f,
     {"env_width", "lfo_width", "velocity_width"}, {0.5f, 0.3f, 0.5f}},
    {id::kLevel, "Level", &Depths::level_db, 60.0f,
     {"env_level", "lfo_level", "velocity_level"}, {6.0f, 3.0f, 6.0f}},
    {id::kTune, "Tune", &Depths::tune_semitones, 48.0f,
     {"env_tune", "lfo_tune", "velocity_tune"}, {12.0f, 0.3f, 1.0f}},
}};
// clang-format on

}  // namespace trucks

#endif
