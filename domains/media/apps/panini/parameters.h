#ifndef DOMAINS_MEDIA_APPS_PANINI_PARAMETERS_H
#define DOMAINS_MEDIA_APPS_PANINI_PARAMETERS_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <vector>

#include "domains/media/libs/audio/dsp/equalizer.h"
#include "domains/media/libs/audio/presets/presets.h"

namespace panini {

// Never change one: projects and presets are saved by them.
struct BandIds {
  const char* name;   // What the player reads.
  const char* shape;  // Null for one that is always a bell.
  const char* freq;
  const char* gain;
  const char* width;
  const char* on;
  const char* channel;
  const char* range;
  const char* threshold;
};
inline constexpr std::array<BandIds, audio::EqualizerSettings::kBands> kBands{{
    {"Low", "low_shape", "low_freq", "low_gain", "low_width", "low_on", "low_channel", "low_range",
     "low_threshold"},
    {"Low Mid", nullptr, "low_mid_freq", "low_mid_gain", "low_mid_width", "low_mid_on",
     "low_mid_channel", "low_mid_range", "low_mid_threshold"},
    {"High Mid", nullptr, "high_mid_freq", "high_mid_gain", "high_mid_width", "high_mid_on",
     "high_mid_channel", "high_mid_range", "high_mid_threshold"},
    {"High", "high_shape", "high_freq", "high_gain", "high_width", "high_on", "high_channel",
     "high_range", "high_threshold"},
}};
inline constexpr char kOutput[] = "output";

// What an outer band can be, in the order of its choices.
struct Kind {
  const char* name;
  audio::BandShape low, high;
  audio::FilterSlope slope = audio::FilterSlope::k12;
};
inline constexpr std::array kKinds{
    Kind{"Bell", audio::BandShape::kBell, audio::BandShape::kBell},
    Kind{"Shelf", audio::BandShape::kLowShelf, audio::BandShape::kHighShelf},
    Kind{"Cut 12", audio::BandShape::kLowCut, audio::BandShape::kHighCut, audio::FilterSlope::k12},
    Kind{"Cut 24", audio::BandShape::kLowCut, audio::BandShape::kHighCut, audio::FilterSlope::k24},
    Kind{"Cut 48", audio::BandShape::kLowCut, audio::BandShape::kHighCut, audio::FilterSlope::k48},
};
// What a band works on, in the order of its choices.
inline constexpr std::array kChannels{"Stereo", "Mid", "Side"};

// How far each band has gone of its range, in dB, for the window to show.
using Moves = std::array<std::atomic<float>, audio::EqualizerSettings::kBands>;

juce::AudioProcessorValueTreeState::ParameterLayout CreateParameters();
const std::vector<audio::FactorySound>& FactorySounds();

// Reads them. Looking one up is slow, so it does that once.
class SettingsReader {
 public:
  explicit SettingsReader(const juce::AudioProcessorValueTreeState& state);
  // Safe on any thread: it takes no lock and allocates nothing.
  audio::EqualizerSettings Read() const;

 private:
  // Not the values that the state keeps, which are a step behind while it tells its
  // listeners about a change.
  struct Band {
    const juce::AudioParameterChoice* shape;
    const juce::AudioParameterFloat &freq, &gain, &width;
    const juce::AudioParameterChoice &on, &channel;
    const juce::AudioParameterFloat &range, &threshold;
  };
  std::vector<Band> bands_;
  const juce::AudioParameterFloat& output_;
};

}  // namespace panini

#endif
