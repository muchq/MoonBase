#include "domains/media/apps/trucks/chances.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "domains/media/apps/trucks/patch.h"
#include "domains/media/libs/audio/dsp/filter.h"
#include "domains/media/libs/audio/plugin/chances.h"

namespace trucks {
namespace {

// Whichever layer is the loudest is what the sound is of, so it is well up, and further the less
// its filter lets through. Metal loses more, with less of it up high than noise has.
void MendLevels(audio::Sound& sound) {
  const auto level = [&](size_t layer) -> float& { return sound[id::kLevels[layer]]; };
  const auto octaves = [&](size_t layer) {
    return std::log2(sound[id::kFilter[layer].cutoff] / 1000.0f);
  };
  // Next to nothing gets through a narrow band.
  const auto band = [&](size_t layer) {
    return sound[id::kFilter[layer].type] == static_cast<float>(audio::FilterType::kBandPass);
  };
  for (size_t layer : {kNoise, kMetal})
    if (band(layer)) sound[id::kFilter[layer].slope] = static_cast<float>(audio::FilterSlope::k12);
  if (level(kBoom) > std::max(level(kNoise), level(kMetal))) {
    level(kBoom) = 0.6f;
  } else if (level(kMetal) > level(kNoise)) {
    level(kMetal) = 0.5f + 0.13f * octaves(kMetal);
  } else {
    level(kNoise) = (band(kNoise) ? 0.65f : 0.5f) + 0.05f * octaves(kNoise);
  }
}

}  // namespace

audio::Chances NewSounds() {
  const auto in_order = audio::Chances::InOrder;
  audio::Chances chances{
      .spans = {{id::kGrain, 300.0f, kSolid, 0.3f},
                {id::kColour, -0.5f, 0.5f},
                {id::kMetalPitch, -12.0f, 12.0f},
                {id::kBoomPitch, 40.0f, 250.0f},
                {id::kDrop, 0.0f, 36.0f},
                {id::kDropTime, 0.01f, 0.2f},
                {id::kShellPitch, 80.0f, 2500.0f},
                {id::kRing, 0.05f, 1.5f},
                {id::kShellMix, 0.0f, 0.35f, 1.5f},
                {id::kDrive, 0.0f, 12.0f, 2.0f},
                {id::kWidth, 0.0f, 1.0f},
                {id::kRate, 0.5f, 20.0f}},
      .picks = {{id::kMetal, in_order({2, 2, 1, 1})},
                {id::kMaterial, in_order({1, 1, 1, 1})},
                {id::kRun, in_order({1, 2, 2})},
                audio::ShapeOf(id::kShape),
                audio::SyncOf(id::kSync)},
      .ways = audio::WaysOf<kSources, kRoutes>(
          {"lfo_drive", "env_tune", "lfo_tune", "velocity_tune", "env_level", "velocity_level",
           "env_noise_level", "velocity_noise_level", "env_metal_level", "velocity_metal_level",
           "env_boom_level", "velocity_boom_level"}),
      .kept = {id::kTune, id::kKeyTrack, id::kChoke, id::kVelocity, id::kLevel},
      .mend = MendLevels,
  };
  for (const char* level : id::kLevels) chances.spans.push_back({level, 0.0f, 0.3f});
  for (const auto& filter : id::kFilter) {
    chances.spans.push_back({filter.cutoff, 1300.0f, 6000.0f});
    chances.spans.push_back({filter.resonance, 0.1f, 0.4f});
    chances.picks.push_back({filter.type, in_order({0, 3, 1, 0})});
    chances.picks.push_back({filter.slope, in_order({2, 1, 0})});
  }
  // Further would take the filter off the top of its layer.
  for (auto& way : chances.ways)
    if (juce::String(way.id).endsWith("_cutoff")) way.most /= 3.0f;
  const auto shape = [&](const id::Contour& ids) {
    chances.spans.insert(chances.spans.end(), {{ids.attack, 0.0f, 0.03f, 4.0f},
                                               {ids.hold, 0.0f, 0.05f, 2.0f},
                                               {ids.decay, 0.08f, 1.2f},
                                               {ids.curve, 0.0f, 0.7f},
                                               {ids.gap, 0.008f, 0.12f},
                                               {ids.bounce, 0.7f, 1.0f}});
    // Mostly once, or else as a clap, a flam or a rattle.
    chances.picks.push_back({ids.hits, {{1, 12}, {2, 1}, {3, 1}, {4, 1}, {7, 0.5f}}});
  };
  for (const auto& ids : id::kContour) shape(ids);
  shape(id::kSpare);
  return chances;
}

}  // namespace trucks
