#ifndef DOMAINS_MEDIA_APPS_FULLMOON_PATCH_H
#define DOMAINS_MEDIA_APPS_FULLMOON_PATCH_H

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

#include "domains/media/libs/audio/dsp/lfo.h"
#include "domains/media/libs/audio/routing/routing.h"

// What a Fullmoon sound is made of, and what can move what.
namespace fullmoon {

using audio::LfoShape;

inline constexpr size_t kOperators = 4;

// Which operators modulate which, and which are heard. An operator only modulates
// ones before it, so working from the last to the first needs no delay.
struct Algorithm {
  // "4>3" is 4 modulating 3, and whatever a chain ends in is heard.
  const char* name;
  std::array<std::array<bool, kOperators>, kOperators> into;  // [from][to]
  std::array<bool, kOperators> heard;

  constexpr size_t voices() const { return static_cast<size_t>(std::ranges::count(heard, true)); }
};

// Projects store the order: only add to the end.
inline constexpr std::array<Algorithm, 8> kAlgorithms{{
    {"4>3>2>1", {{{}, {1}, {0, 1}, {0, 0, 1}}}, {1}},
    {"3+4>2>1", {{{}, {1}, {0, 1}, {0, 1}}}, {1}},
    {"3>2>1, 4>1", {{{}, {1}, {0, 1}, {1}}}, {1}},
    {"4>3>1, 2>1", {{{}, {1}, {1}, {0, 0, 1}}}, {1}},
    {"2>1, 4>3", {{{}, {1}, {}, {0, 0, 1}}}, {1, 0, 1}},
    {"4>1+2+3", {{{}, {}, {}, {1, 1, 1}}}, {1, 1, 1}},
    {"4>3, 2, 1", {{{}, {}, {}, {0, 0, 1}}}, {1, 1, 1}},
    {"4, 3, 2, 1", {}, {1, 1, 1, 1}},
}};

struct Contour {
  float attack_s = 0.001f;
  float decay_s = 0.6f;
  float sustain = 0.5f;  // 0..1
  float release_s = 0.3f;

  bool operator==(const Contour&) const = default;
};

// From the plainest to the brightest. A half is a sine with nothing below its middle.
enum class Wave : std::uint8_t { kSine, kHalf, kTriangle, kSaw, kSquare };
inline constexpr std::array<const char*, 5> kWaves{"Sine", "Half", "Triangle", "Saw", "Square"};

// A wave. Heard, its level is how loud it is. Modulating another, it is how far that
// one's sidebands reach.
struct Operator {
  float coarse = 1.0f;  // Harmonic of the note, 0..16, where 0 is an octave below.
  float fine = 0.0f;    // Added to that, 0..1.
  float level = 0.0f;   // 0..1
  Contour contour;
  Wave wave = Wave::kSine;

  float ratio() const { return std::max(coarse, 0.5f) + fine; }
  bool operator==(const Operator&) const = default;
};

// How far the LFO moves each control it can reach, at full swing. Zero is not
// routed, and a negative depth moves the other way.
struct Depths {
  float tune_semitones = 0.0f;
  float level_1 = 0.0f;
  float level_2 = 0.0f;
  float level_3 = 0.0f;
  float level_4 = 0.0f;
  float feedback = 0.0f;
  float level_db = 0.0f;
  float spread = 0.0f;

  bool operator==(const Depths&) const = default;
};
inline constexpr std::array<float Depths::*, kOperators> kLevelDepths{
    &Depths::level_1, &Depths::level_2, &Depths::level_3, &Depths::level_4};

// Everything a player can set, in the units the engine uses.
struct Patch {
  std::array<Operator, kOperators> operators{{
      {.level = 1.0f, .contour = {.sustain = 0.6f}},
      {.level = 0.45f, .contour = {.sustain = 0.3f}},
  }};
  int algorithm = 0;      // In kAlgorithms.
  float feedback = 0.0f;  // Of operator 4 into itself, 0..1.
  float tune_semitones = 0.0f;
  float glide_s = 0.0f;   // From the last note struck.
  float level = 0.5f;     // Linear gain, 0..1.
  float spread = 0.5f;    // How far apart the notes of a chord are, left to right, 0..1.
  float velocity = 0.7f;  // How much a soft note turns every operator down, 0..1.
  float lfo_hz = 6.0f;
  LfoShape lfo_shape = LfoShape::kTriangle;
  int lfo_sync = 0;  // Which of kNoteLengths it lasts, or 0 for lfo_hz.
  Depths lfo;        // It swings each way from where a control is set.

  const Algorithm& wiring() const { return kAlgorithms[static_cast<size_t>(algorithm)]; }
  bool operator==(const Patch&) const = default;
};

// Hosts store these IDs in saved sessions and automation: never change one.
namespace id {
struct Operator {
  const char *wave, *coarse, *fine, *level, *attack, *decay, *sustain, *release;
};
inline constexpr std::array<Operator, kOperators> kOperator{{
    {"wave_1", "ratio_1", "fine_1", "level_1", "attack_1", "decay_1", "sustain_1", "release_1"},
    {"wave_2", "ratio_2", "fine_2", "level_2", "attack_2", "decay_2", "sustain_2", "release_2"},
    {"wave_3", "ratio_3", "fine_3", "level_3", "attack_3", "decay_3", "sustain_3", "release_3"},
    {"wave_4", "ratio_4", "fine_4", "level_4", "attack_4", "decay_4", "sustain_4", "release_4"},
}};
inline constexpr char kAlgorithm[] = "algorithm";
inline constexpr char kFeedback[] = "feedback";
inline constexpr char kTune[] = "tune";
inline constexpr char kGlide[] = "glide";
inline constexpr char kLevel[] = "level";
inline constexpr char kSpread[] = "spread";
inline constexpr char kVelocity[] = "velocity";
inline constexpr char kRate[] = "rate";
inline constexpr char kShape[] = "shape";
inline constexpr char kSync[] = "sync";
}  // namespace id

using Source = audio::Source<Patch, Depths>;
inline constexpr std::array kSources{Source{"LFO", &Patch::lfo, 0}};

using Route = audio::Route<Depths, kSources.size()>;
inline constexpr std::array<Route, 8> kRoutes{{
    {id::kTune, "Tune", &Depths::tune_semitones, 24.0f, {"lfo_tune"}, {0.15f}},
    {id::kOperator[0].level, "Op 1 Level", &Depths::level_1, 1.0f, {"lfo_level_1"}, {0.2f}},
    {id::kOperator[1].level, "Op 2 Level", &Depths::level_2, 1.0f, {"lfo_level_2"}, {0.2f}},
    {id::kOperator[2].level, "Op 3 Level", &Depths::level_3, 1.0f, {"lfo_level_3"}, {0.2f}},
    {id::kOperator[3].level, "Op 4 Level", &Depths::level_4, 1.0f, {"lfo_level_4"}, {0.2f}},
    {id::kFeedback, "Feedback", &Depths::feedback, 1.0f, {"lfo_feedback"}, {0.2f}},
    {id::kLevel, "Level", &Depths::level_db, 60.0f, {"lfo_level"}, {3.0f}},
    {id::kSpread, "Spread", &Depths::spread, 1.0f, {"lfo_spread"}, {0.3f}},
}};

}  // namespace fullmoon

#endif
