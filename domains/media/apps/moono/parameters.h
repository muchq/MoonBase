#ifndef DOMAINS_MEDIA_APPS_MOONO_PARAMETERS_H
#define DOMAINS_MEDIA_APPS_MOONO_PARAMETERS_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <utility>

#include "domains/media/apps/moono/voice.h"

namespace moono {

// Hosts store these IDs in saved sessions and automation: never change one.
namespace id {
inline constexpr char kWave[] = "wave";
inline constexpr char kTune[] = "tune";
inline constexpr char kWidth[] = "width";
inline constexpr char kSubShape[] = "sub_shape";
inline constexpr char kSubOctave[] = "sub_octave";
inline constexpr char kSubLevel[] = "sub_level";
inline constexpr char kGlide[] = "glide";
inline constexpr char kGlideMode[] = "glide_mode";
inline constexpr char kCutoff[] = "cutoff";
inline constexpr char kResonance[] = "resonance";
inline constexpr char kAttack[] = "attack";
inline constexpr char kDecay[] = "decay";
inline constexpr char kSustain[] = "sustain";
inline constexpr char kRelease[] = "release";
inline constexpr char kLevel[] = "level";
inline constexpr char kRate[] = "rate";
inline constexpr char kShape[] = "shape";
}  // namespace id

// Something that can move a control.
struct Source {
  const char* name;
  Depths Patch::*depths;
  size_t index;  // Into Route::ids.
};
inline constexpr Source kLfo{"LFO", &Patch::lfo, 0};
inline constexpr Source kEnvelope{"Envelope", &Patch::envelope, 1};
inline constexpr std::array kSources{kLfo, kEnvelope};

// A control the sources can move. `span` is its whole travel, in the units of
// the depth.
struct Route {
  const char* id;
  const char* name;
  float Depths::*depth;
  float span;
  // By source: the depth parameters, and the depths a new route starts at.
  std::array<const char*, kSources.size()> ids;
  std::array<float, kSources.size()> starts;
  int version = 1;  // Of the depth parameters.
};
inline constexpr std::array<Route, 6> kRoutes{{
    {id::kTune,
     "Tune",
     &Depths::tune_semitones,
     24.0f,
     {"lfo_tune", "envelope_tune"},
     {0.15f, 12.0f}},
    {id::kWidth,
     "Width",
     &Depths::pulse_width,
     0.45f,
     {"lfo_width", "envelope_width"},
     {0.2f, 0.25f}},
    {id::kCutoff,
     "Cutoff",
     &Depths::cutoff_octaves,
     9.96578f,  // 20 Hz to 20 kHz.
     {"lfo_cutoff", "envelope_cutoff"},
     {1.0f, 2.0f}},
    {id::kResonance,
     "Resonance",
     &Depths::resonance,
     1.0f,
     {"lfo_resonance", "envelope_resonance"},
     {0.2f, 0.3f}},
    {id::kLevel, "Level", &Depths::level_db, 60.0f, {"lfo_level", "envelope_level"}, {3.0f, 3.0f}},
    {id::kSubLevel,
     "Sub Level",
     &Depths::sub_level,
     1.0f,
     {"lfo_sub_level", "envelope_sub_level"},
     {0.2f, 0.5f},
     2},
}};

juce::AudioProcessorValueTreeState::ParameterLayout CreateParameters();

// Reads the current settings, which must outlive it. Looking a parameter up is
// slow, so it does that once.
class PatchReader {
 public:
  explicit PatchReader(const juce::AudioProcessorValueTreeState& state);

  // Safe on any thread: it takes no lock and allocates nothing.
  Patch Read() const;

 private:
  using Value = const std::atomic<float>*;
  Value wave_;
  Value sub_shape_;
  Value sub_octave_;
  Value glide_mode_;
  Value shape_;
  Value level_;
  std::array<std::pair<Value, float Patch::*>, 11> controls_;
  std::array<std::array<Value, kRoutes.size()>, kSources.size()> depths_;  // By source.
};

}  // namespace moono

#endif
