#ifndef DOMAINS_MEDIA_APPS_BILLIONAIRE_PATCH_H
#define DOMAINS_MEDIA_APPS_BILLIONAIRE_PATCH_H

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

#include "domains/media/libs/audio/dsp/envelope.h"
#include "domains/media/libs/audio/dsp/filter.h"
#include "domains/media/libs/audio/dsp/lfo.h"
#include "domains/media/libs/audio/routing/routing.h"

// What a Billionaire sound is made of, and what can move what.
namespace billionaire {

using audio::FilterSlope;
using audio::LfoRun;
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
  // Whether the first operator can be a clean sub, with something else to go over it.
  constexpr bool has_sub() const { return heard[0] && voices() > 1; }
};

// Projects store the order: only add to the end.
inline constexpr std::array<Algorithm, 9> kAlgorithms{{
    {"4>3>2>1", {{{}, {1}, {0, 1}, {0, 0, 1}}}, {1}},
    {"3+4>2>1", {{{}, {1}, {0, 1}, {0, 1}}}, {1}},
    {"3>2>1, 4>1", {{{}, {1}, {0, 1}, {1}}}, {1}},
    {"4>3>1, 2>1", {{{}, {1}, {1}, {0, 0, 1}}}, {1}},
    {"2>1, 4>3", {{{}, {1}, {}, {0, 0, 1}}}, {1, 0, 1}},
    {"4>1+2+3", {{{}, {}, {}, {1, 1, 1}}}, {1, 1, 1}},
    {"4>3, 2, 1", {{{}, {}, {}, {0, 0, 1}}}, {1, 1, 1}},
    {"4, 3, 2, 1", {}, {1, 1, 1, 1}},
    {"4>3>2, 1", {{{}, {}, {0, 1}, {0, 0, 1}}}, {1, 1}},
}};

using Contour = audio::Envelope::Settings;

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

enum class FilterChoice : std::uint8_t { kOff, kLowPass, kHighPass, kBandPass, kNotches };

struct Swing {
  float hz = 6.0f;
  LfoShape shape = LfoShape::kTriangle;
  int sync = 0;  // Which of kNoteLengths it lasts, or 0 for hz.
  LfoRun run = LfoRun::kFree;

  bool operator==(const Swing&) const = default;
};

// How far an LFO moves each control it can reach, at full swing. Zero is not
// routed, and a negative depth moves the other way.
struct Depths {
  float tune_semitones = 0.0f;
  float ratio_1 = 0.0f;
  float ratio_2 = 0.0f;
  float ratio_3 = 0.0f;
  float ratio_4 = 0.0f;
  float fine_1 = 0.0f;
  float fine_2 = 0.0f;
  float fine_3 = 0.0f;
  float fine_4 = 0.0f;
  float level_1 = 0.0f;
  float level_2 = 0.0f;
  float level_3 = 0.0f;
  float level_4 = 0.0f;
  float feedback = 0.0f;
  float cutoff_octaves = 0.0f;
  float resonance = 0.0f;
  float drive_db = 0.0f;
  float distortion = 0.0f;
  float tone_octaves = 0.0f;
  float level_db = 0.0f;
  float spread = 0.0f;

  bool operator==(const Depths&) const = default;
};
using OperatorDepths = std::array<float Depths::*, kOperators>;
inline constexpr OperatorDepths kRatioDepths{&Depths::ratio_1, &Depths::ratio_2, &Depths::ratio_3,
                                             &Depths::ratio_4};
inline constexpr OperatorDepths kFineDepths{&Depths::fine_1, &Depths::fine_2, &Depths::fine_3,
                                            &Depths::fine_4};
inline constexpr OperatorDepths kLevelDepths{&Depths::level_1, &Depths::level_2, &Depths::level_3,
                                             &Depths::level_4};

// Mono has one note at a time, and goes back to the last key still down. In Legato a key
// pressed while another is down slides there without starting the sound again, and no
// other glides.
enum class VoiceMode { kPoly, kMono, kLegato };

// Everything a player can set, in the units the engine uses.
struct Patch {
  std::array<Operator, kOperators> operators{{
      {.level = 1.0f, .contour = {.sustain = 0.6f}},
      {.level = 0.45f, .contour = {.sustain = 0.3f}},
  }};
  int algorithm = 0;      // In kAlgorithms.
  float feedback = 0.0f;  // Of operator 4 into itself, 0..1.
  float tune_semitones = 0.0f;
  VoiceMode voice_mode = VoiceMode::kPoly;
  float glide_s = 0.0f;   // From the last note struck.
  float level = 0.5f;     // Linear gain, 0..1.
  float spread = 0.5f;    // How far apart the notes of a chord are, left to right, 0..1.
  float velocity = 0.7f;  // How much a soft note turns every operator down, 0..1.
  FilterChoice filter = FilterChoice::kOff;
  FilterSlope slope = FilterSlope::k24;
  float cutoff_hz = 1400.0f;
  float resonance = 0.15f;  // 0..1
  float drive_db = 0.0f;    // Into the filter.
  float key_track = 0.5f;   // How much of its pitch each note adds to the cutoff, 0..1.
  float distortion = 0.0f;  // Of what the filter leaves, 0..1.
  float tone_hz = 6000.0f;  // What it makes above this is taken away.
  // Operator 1 goes round the filter and the distortion, for a bass whose bottom holds
  // while the rest moves. The rest makes way for it.
  bool clean_sub = false;
  std::array<Swing, 2> swings{{{}, {.hz = 0.5f}}};
  // What each of those moves, each way from where a control is set.
  Depths lfo_1, lfo_2;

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
inline constexpr char kVoiceMode[] = "voice_mode";
inline constexpr char kGlide[] = "glide";
inline constexpr char kLevel[] = "level";
inline constexpr char kSpread[] = "spread";
inline constexpr char kVelocity[] = "velocity";
inline constexpr char kFilterType[] = "filter_type";
inline constexpr char kFilterSlope[] = "filter_slope";
inline constexpr char kCutoff[] = "cutoff";
inline constexpr char kResonance[] = "resonance";
inline constexpr char kDrive[] = "filter_drive";
inline constexpr char kKeyTrack[] = "filter_key_track";
inline constexpr char kDistortion[] = "distortion";
inline constexpr char kTone[] = "tone";
inline constexpr char kCleanSub[] = "clean_sub";
struct Swing {
  const char *shape, *sync, *rate, *run;
};
inline constexpr std::array<Swing, 2> kSwing{{
    {"shape", "sync", "rate", "run"},
    {"shape_2", "sync_2", "rate_2", "run_2"},
}};
}  // namespace id

using Source = audio::Source<Patch, Depths>;
inline constexpr std::array kSources{Source{"LFO 1", &Patch::lfo_1, 0},
                                     Source{"LFO 2", &Patch::lfo_2, 1}};

using Route = audio::Route<Depths, kSources.size()>;
inline constexpr std::array<Route, 21> kRoutes{{
    {id::kTune, "Tune", &Depths::tune_semitones, 24.0f, {"lfo_tune", "lfo_2_tune"}, {0.15f, 0.15f}},
    {id::kOperator[0].coarse,
     "Op 1 Ratio",
     &Depths::ratio_1,
     16.0f,
     {"lfo_ratio_1", "lfo_2_ratio_1"},
     {1.0f, 1.0f}},
    {id::kOperator[0].fine,
     "Op 1 Fine",
     &Depths::fine_1,
     1.0f,
     {"lfo_fine_1", "lfo_2_fine_1"},
     {0.02f, 0.02f}},
    {id::kOperator[0].level,
     "Op 1 Level",
     &Depths::level_1,
     1.0f,
     {"lfo_level_1", "lfo_2_level_1"},
     {0.2f, 0.2f}},
    {id::kOperator[1].coarse,
     "Op 2 Ratio",
     &Depths::ratio_2,
     16.0f,
     {"lfo_ratio_2", "lfo_2_ratio_2"},
     {1.0f, 1.0f}},
    {id::kOperator[1].fine,
     "Op 2 Fine",
     &Depths::fine_2,
     1.0f,
     {"lfo_fine_2", "lfo_2_fine_2"},
     {0.02f, 0.02f}},
    {id::kOperator[1].level,
     "Op 2 Level",
     &Depths::level_2,
     1.0f,
     {"lfo_level_2", "lfo_2_level_2"},
     {0.2f, 0.2f}},
    {id::kOperator[2].coarse,
     "Op 3 Ratio",
     &Depths::ratio_3,
     16.0f,
     {"lfo_ratio_3", "lfo_2_ratio_3"},
     {1.0f, 1.0f}},
    {id::kOperator[2].fine,
     "Op 3 Fine",
     &Depths::fine_3,
     1.0f,
     {"lfo_fine_3", "lfo_2_fine_3"},
     {0.02f, 0.02f}},
    {id::kOperator[2].level,
     "Op 3 Level",
     &Depths::level_3,
     1.0f,
     {"lfo_level_3", "lfo_2_level_3"},
     {0.2f, 0.2f}},
    {id::kOperator[3].coarse,
     "Op 4 Ratio",
     &Depths::ratio_4,
     16.0f,
     {"lfo_ratio_4", "lfo_2_ratio_4"},
     {1.0f, 1.0f}},
    {id::kOperator[3].fine,
     "Op 4 Fine",
     &Depths::fine_4,
     1.0f,
     {"lfo_fine_4", "lfo_2_fine_4"},
     {0.02f, 0.02f}},
    {id::kOperator[3].level,
     "Op 4 Level",
     &Depths::level_4,
     1.0f,
     {"lfo_level_4", "lfo_2_level_4"},
     {0.2f, 0.2f}},
    {id::kFeedback,
     "Feedback",
     &Depths::feedback,
     1.0f,
     {"lfo_feedback", "lfo_2_feedback"},
     {0.2f, 0.2f}},
    {id::kCutoff,
     "Cutoff",
     &Depths::cutoff_octaves,
     10.0f,
     {"lfo_cutoff", "lfo_2_cutoff"},
     {1.0f, 1.0f}},
    {id::kResonance,
     "Resonance",
     &Depths::resonance,
     1.0f,
     {"lfo_resonance", "lfo_2_resonance"},
     {0.2f, 0.2f}},
    {id::kDrive,
     "Filter Drive",
     &Depths::drive_db,
     24.0f,
     {"lfo_drive", "lfo_2_drive"},
     {6.0f, 6.0f}},
    {id::kDistortion,
     "Distortion Drive",
     &Depths::distortion,
     1.0f,
     {"lfo_distortion", "lfo_2_distortion"},
     {0.2f, 0.2f}},
    {id::kTone, "Tone", &Depths::tone_octaves, 10.0f, {"lfo_tone", "lfo_2_tone"}, {1.0f, 1.0f}},
    {id::kLevel, "Level", &Depths::level_db, 60.0f, {"lfo_level", "lfo_2_level"}, {3.0f, 3.0f}},
    {id::kSpread, "Spread", &Depths::spread, 1.0f, {"lfo_spread", "lfo_2_spread"}, {0.3f, 0.3f}},
}};

}  // namespace billionaire

#endif
