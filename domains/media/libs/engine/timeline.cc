#include "domains/media/libs/engine/timeline.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

namespace engine {
namespace {

// The last one that begins by `at`, or the first.
template <typename Stretches, typename Of>
const auto& Find(const Stretches& stretches, double at, Of of) {
  const auto next = std::ranges::upper_bound(stretches, at, {}, of);
  return next == stretches.begin() ? *next : *std::prev(next);
}

}  // namespace

TempoMap::TempoMap(std::vector<Tempo> tempo) {
  std::ranges::stable_sort(tempo, {}, &Tempo::at);
  if (tempo.empty()) tempo.emplace_back();
  for (const auto& [at, asked] : tempo) {
    const double bpm = std::isfinite(asked) ? std::clamp(asked, kSlowest, kFastest) : Tempo().bpm;
    const double tick = stretches_.empty() ? 0.0 : static_cast<double>(std::max(at, Tick{0}));
    const double seconds = stretches_.empty() ? 0.0 : SecondsAt(tick);
    stretches_.push_back({tick, seconds, bpm});
  }
}

double TempoMap::SecondsAt(double tick) const {
  const auto& in = Find(stretches_, tick, &Stretch::tick);
  return in.seconds + (tick - in.tick) * in.SecondsPerTick();
}

double TempoMap::TickAt(double seconds) const {
  const auto& in = Find(stretches_, seconds, &Stretch::seconds);
  return in.tick + (seconds - in.seconds) / in.SecondsPerTick();
}

double TempoMap::BpmAt(double tick) const { return Find(stretches_, tick, &Stretch::tick).bpm; }

}  // namespace engine
