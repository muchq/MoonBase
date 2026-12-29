#ifndef DOMAINS_MEDIA_APPS_HOPSCOTCH_PARAMETERS_H
#define DOMAINS_MEDIA_APPS_HOPSCOTCH_PARAMETERS_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <span>
#include <vector>

#include "domains/media/libs/audio/dsp/delay.h"
#include "domains/media/libs/audio/dsp/song.h"
#include "domains/media/libs/audio/presets/presets.h"

namespace hopscotch {

// Never change one: projects and presets are saved by them.
namespace id {
inline constexpr char kNote[] = "note";
inline constexpr char kTime[] = "time";
inline constexpr char kFeedback[] = "feedback";
inline constexpr char kLowCut[] = "low_cut";
inline constexpr char kHighCut[] = "high_cut";
inline constexpr char kPingPong[] = "ping_pong";
inline constexpr char kMix[] = "mix";
}  // namespace id

// What Sync offers after "Off", which leaves it to Time. Two bars and more are too long.
inline constexpr std::span kNotes = std::span(audio::kNoteLengths).subspan(3);

juce::AudioProcessorValueTreeState::ParameterLayout CreateParameters();
const std::vector<audio::FactorySound>& FactorySounds();

// Reads them. Looking one up is slow, so it does that once.
class SettingsReader {
 public:
  explicit SettingsReader(const juce::AudioProcessorValueTreeState& state);
  // Safe on any thread: it takes no lock and allocates nothing.
  audio::DelaySettings Read(const audio::Song& song) const;
  // Whether the song sets the time.
  bool synced() const { return note_ >= 0.5f; }

 private:
  const std::atomic<float>&note_, &time_, &feedback_, &low_cut_, &high_cut_, &ping_pong_, &mix_;
};

}  // namespace hopscotch

#endif
