#include "domains/media/libs/audio/plugin/chances.h"

#include <algorithm>

namespace audio {

Chances::Pick ShapeOf(const char* id) {
  return {id, Chances::InOrder({6, 2, 1, 2, 1, 1, 1, 1, 1})};
}

Chances::Pick SyncOf(const char* id) {
  return {id, Chances::InOrder({8, 0, 1, 1, 0, 1, 0, 1, 2, 0, 1, 2, 1, 0, 1, 0, 0, 0, 0})};
}

Chances::Pick UnisonOf(const char* id) { return {id, Chances::InOrder({5, 1, 2, 1, 1, 0, 1})}; }

void OpenFilter(Sound& sound, FilterType type) {
  if (type != FilterType::kHighPass && type != FilterType::kBandPass) return;
  float& cutoff = sound["cutoff"];
  if (type == FilterType::kHighPass) {
    cutoff = std::max(cutoff / 40.0f, 20.0f);
  } else {
    cutoff = std::min(cutoff, 500.0f);
    sound["filter_slope"] = static_cast<float>(FilterSlope::k12);
  }
  // Opening these takes them away from the note.
  for (const char* id : {"envelope_cutoff", "envelope_2_cutoff"})
    if (const auto depth = sound.find(id); depth != sound.end()) depth->second *= 0.3f;
}

}  // namespace audio
