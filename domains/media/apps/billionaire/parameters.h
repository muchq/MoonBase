#ifndef DOMAINS_MEDIA_APPS_BILLIONAIRE_PARAMETERS_H
#define DOMAINS_MEDIA_APPS_BILLIONAIRE_PARAMETERS_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <utility>
#include <vector>

#include "domains/media/apps/billionaire/patch.h"
#include "domains/media/libs/audio/plugin/depths.h"

namespace billionaire {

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

  Value algorithm_;
  Value voice_mode_;
  Value filter_;
  Value slope_;
  Value clean_sub_;
  Value level_;
  std::vector<std::pair<Value, float Patch::*>> controls_;
  std::array<Value, kOperators> waves_;
  std::array<std::array<Value, 4>, kSources.size()> swings_;  // Shape, sync, rate and run.
  std::array<std::vector<std::pair<Value, float Operator::*>>, kOperators> operators_;
  std::array<std::vector<std::pair<Value, float Contour::*>>, kOperators> contours_;
  audio::DepthReader<kSources, kRoutes> depths_;
};

}  // namespace billionaire

#endif
