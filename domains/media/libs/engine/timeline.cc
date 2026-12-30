#include "domains/media/libs/engine/timeline.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

namespace engine {
namespace {

// The last one that begins by `at`, or the first.
template <typename Stretches, typename Of>
const auto& Find(const Stretches& stretches, auto at, Of of) {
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

MeterMap::MeterMap(std::vector<Meter> meters) {
  std::ranges::stable_sort(meters, {}, &Meter::at);
  if (meters.empty()) meters.emplace_back();
  for (const auto& [at, beats, unit] : meters) {
    const Meter meter{std::max(at, Tick{0}), std::max(beats, 1), std::clamp(unit, 1, 64)};
    if (meters_.empty()) meters_.push_back({0, meter.beats, meter.unit});
    meters_.push_back(meter);
  }
}

const Meter& MeterMap::At(Tick tick) const { return Find(meters_, tick, &Meter::at); }

MeterMap::Beat MeterMap::Next(Tick tick) const {
  tick = std::max(tick, Tick{0});
  const Meter& in = At(tick);
  const Tick length = TicksPerBeat(in);
  const Tick beat = (tick - in.at + length - 1) / length;
  const Tick at = in.at + beat * length;
  const auto next = std::ranges::upper_bound(meters_, tick, {}, &Meter::at);
  if (next != meters_.end() && next->at <= at) return {next->at, true};
  return {at, beat % in.beats == 0};
}

}  // namespace engine
