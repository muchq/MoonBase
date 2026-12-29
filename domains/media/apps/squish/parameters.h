#ifndef DOMAINS_MEDIA_APPS_SQUISH_PARAMETERS_H
#define DOMAINS_MEDIA_APPS_SQUISH_PARAMETERS_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <vector>

#include "domains/media/libs/audio/dsp/compressor.h"
#include "domains/media/libs/audio/presets/presets.h"

namespace squish {

// Never change one: projects and presets are saved by them.
namespace id {
inline constexpr char kThreshold[] = "threshold";
inline constexpr char kRatio[] = "ratio";
inline constexpr char kKnee[] = "knee";
inline constexpr char kAttack[] = "attack";
inline constexpr char kRelease[] = "release";
inline constexpr char kSidechain[] = "sidechain";
inline constexpr char kLowCut[] = "low_cut";
inline constexpr char kMakeup[] = "makeup";
inline constexpr char kMix[] = "mix";
}  // namespace id

juce::AudioProcessorValueTreeState::ParameterLayout CreateParameters();
const std::vector<audio::FactorySound>& FactorySounds();

// Reads them. Looking one up is slow, so it does that once.
class SettingsReader {
 public:
  explicit SettingsReader(const juce::AudioProcessorValueTreeState& state);
  // Safe on any thread: it takes no lock and allocates nothing.
  audio::CompressorSettings Read() const;

 private:
  const std::atomic<float>&threshold_, &ratio_, &knee_, &attack_, &release_, &sidechain_, &low_cut_,
      &makeup_, &mix_;
};

}  // namespace squish

#endif
