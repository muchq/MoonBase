#ifndef DOMAINS_MEDIA_LIBS_AUDIO_PLUGIN_DEPTHS_H
#define DOMAINS_MEDIA_LIBS_AUDIO_PLUGIN_DEPTHS_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <type_traits>

#include "domains/media/libs/audio/plugin/parameters.h"

// A parameter for how far each source moves each control, from the tables that
// routing.h describes.
namespace audio {

// `unit_of` picks the Unit for a route. The depths start as they are in `initial`.
template <const auto& kSources, const auto& kRoutes, typename Patch, typename UnitOf>
void AddDepths(juce::AudioProcessorValueTreeState::ParameterLayout& layout, const Patch& initial,
               UnitOf unit_of) {
  for (const auto& source : kSources)
    for (const auto& route : kRoutes)
      layout.add(FloatOn(route.ids[source.index], juce::String(source.name) + " to " + route.name,
                         // Finer near nothing, for a light vibrato.
                         juce::NormalisableRange<float>(-route.span, route.span, 0.0f, 0.5f, true),
                         initial.*source.depths.*route.depth, unit_of(route),
                         std::max(source.version, route.version)));
}

// Reads those parameters. Looking one up is slow, so it does that once.
template <const auto& kSources, const auto& kRoutes>
class DepthReader {
 public:
  using Patch = typename std::remove_cvref_t<decltype(kSources[0])>::Patch;

  explicit DepthReader(const juce::AudioProcessorValueTreeState& state) {
    for (const auto& source : kSources)
      for (size_t i = 0; i < kRoutes.size(); ++i)
        depths_[source.index][i] = state.getRawParameterValue(kRoutes[i].ids[source.index]);
  }

  // Safe on any thread: it takes no lock and allocates nothing.
  void Read(Patch& patch) const {
    for (const auto& source : kSources)
      for (size_t i = 0; i < kRoutes.size(); ++i)
        patch.*source.depths.*kRoutes[i].depth = depths_[source.index][i]->load();
  }

 private:
  std::array<std::array<const std::atomic<float>*, kRoutes.size()>, kSources.size()> depths_;
};

}  // namespace audio

#endif
