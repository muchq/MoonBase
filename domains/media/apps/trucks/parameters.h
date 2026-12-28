#ifndef DOMAINS_MEDIA_APPS_TRUCKS_PARAMETERS_H
#define DOMAINS_MEDIA_APPS_TRUCKS_PARAMETERS_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <utility>
#include <vector>

#include "domains/media/apps/trucks/patch.h"
#include "domains/media/libs/audio/plugin/depths.h"

namespace trucks {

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
  using Stages = std::vector<std::pair<Value, float Contour::*>>;

  std::vector<std::pair<Value, float Patch::*>> controls_;
  std::array<Stages, kLayers> contours_;
  Stages spare_;
  std::array<Value, kLayers> levels_;
  std::array<std::array<Value, 4>, kFiltered> filters_;  // Type, slope, cutoff and resonance.
  std::array<Value, 4> swing_;                           // Shape, sync, rate and run.
  Value metal_;
  Value material_;
  Value choke_;
  Value level_;
  audio::DepthReader<kSources, kRoutes> depths_;
};

}  // namespace trucks

#endif
