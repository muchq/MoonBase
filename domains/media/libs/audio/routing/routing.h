#ifndef DOMAINS_MEDIA_LIBS_AUDIO_ROUTING_ROUTING_H
#define DOMAINS_MEDIA_LIBS_AUDIO_ROUTING_ROUTING_H

#include <array>
#include <cstddef>
#include <type_traits>

namespace audio {

// What moves what in a synth, and how far. A synth describes its sound with a
// `Patch`, and what one source does to its controls with a `Depths`: a float for
// each, where zero is not routed. Two tables, of these, say the rest.

// Something that can move a control.
template <typename PatchType, typename DepthsType>
struct Source {
  using Patch = PatchType;
  using Depths = DepthsType;

  const char* name;
  Depths Patch::*depths;
  size_t index;     // Its place in the table, and in Route's arrays.
  int version = 1;  // Of its depth parameters, unless the route's is later.
};

// A control the sources can move. `span` is its whole travel, in the units of
// the depth.
template <typename Depths, size_t kSourceCount>
struct Route {
  const char* id;
  const char* name;
  float Depths::*depth;
  float span;
  // By source: the depth parameters, and the depths a new route starts at.
  std::array<const char*, kSourceCount> ids;
  std::array<float, kSourceCount> starts;
  int version = 1;  // Of the depth parameters, unless the source's is later.
};

// How far the sources in a table move each control, together. The depths follow
// the patch smoothly, so that a new route never clicks.
template <const auto& kSources, const auto& kRoutes>
class Modulation {
 public:
  using Patch = typename std::remove_cvref_t<decltype(kSources[0])>::Patch;
  using Depths = typename std::remove_cvref_t<decltype(kSources[0])>::Depths;
  using Levels = std::array<float, kSources.size()>;

  void Snap(const Patch& patch) {
    for (const auto& source : kSources) depths_[source.index] = patch.*source.depths;
  }

  // Once a sample.
  void Follow(const Patch& patch, float coefficient) {
    for (const auto& source : kSources) {
      for (const auto& route : kRoutes) {
        float& depth = depths_[source.index].*route.depth;
        depth += coefficient * (patch.*source.depths.*route.depth - depth);
      }
    }
  }

  // With each source at its level. Voices that share this can each have their own
  // levels: one envelope a voice, say, and an LFO that is the same for all.
  float Of(float Depths::*control, const Levels& levels) const {
    float moved = 0.0f;
    for (size_t i = 0; i < kSources.size(); ++i) moved += levels[i] * depths_[i].*control;
    return moved;
  }

 private:
  std::array<Depths, kSources.size()> depths_{};
};

}  // namespace audio

#endif
