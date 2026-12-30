#ifndef DOMAINS_MEDIA_APPS_BELFRY_PARAMETERS_H
#define DOMAINS_MEDIA_APPS_BELFRY_PARAMETERS_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <vector>

#include "domains/media/libs/audio/dsp/reverb.h"
#include "domains/media/libs/audio/presets/presets.h"

namespace belfry {

// Never change one: projects and presets are saved by them.
namespace id {
inline constexpr char kSize[] = "size";
inline constexpr char kDecay[] = "decay";
inline constexpr char kPreDelay[] = "pre_delay";
inline constexpr char kDamping[] = "damping";
inline constexpr char kLowCut[] = "low_cut";
inline constexpr char kFlutter[] = "flutter";
inline constexpr char kBats[] = "bats";
inline constexpr char kWidth[] = "width";
inline constexpr char kMix[] = "mix";
}  // namespace id

juce::AudioProcessorValueTreeState::ParameterLayout CreateParameters();
const std::vector<audio::FactorySound>& FactorySounds();

// Reads them. Looking one up is slow, so it does that once.
class SettingsReader {
 public:
  explicit SettingsReader(const juce::AudioProcessorValueTreeState& state);
  // Safe on any thread: it takes no lock and allocates nothing.
  audio::ReverbSettings Read() const;

 private:
  const std::atomic<float>&size_, &decay_, &pre_delay_, &damping_, &low_cut_, &flutter_, &bats_,
      &width_, &mix_;
};

}  // namespace belfry

#endif
