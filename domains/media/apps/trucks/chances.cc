#include "domains/media/apps/trucks/chances.h"

#include <algorithm>

#include "domains/media/apps/trucks/patch.h"
#include "domains/media/libs/audio/plugin/chances.h"

namespace trucks {
namespace {

// Whichever layer is the loudest is what the sound is of, so it is well up.
void MendLevels(audio::Sound& sound) {
  float& lead = sound[std::ranges::max(id::kLevels, {}, [&](const char* id) { return sound[id]; })];
  lead = std::max(lead, 0.6f);
}

}  // namespace

audio::Chances NewSounds() {
  const auto in_order = audio::Chances::InOrder;
  audio::Chances chances{
      .spans = {{id::kGrain, 300.0f, kSolid, 0.3f},
                {id::kColour, -0.8f, 0.8f},
                {id::kMetalPitch, -12.0f, 12.0f},
                {id::kBoomPitch, 40.0f, 250.0f},
                {id::kDrop, 0.0f, 36.0f},
                {id::kDropTime, 0.01f, 0.2f},
                {id::kShellPitch, 80.0f, 2500.0f},
                {id::kRing, 0.05f, 1.5f},
                {id::kShellMix, 0.0f, 0.8f, 2.0f},
                {id::kDrive, 0.0f, 12.0f, 2.0f},
                {id::kWidth, 0.0f, 1.0f},
                {id::kRate, 0.5f, 20.0f}},
      .picks = {{id::kMetal, in_order({2, 2, 1, 1})},
                {id::kMaterial, in_order({1, 1, 1, 1})},
                {id::kRun, in_order({1, 2, 2})},
                audio::ShapeOf(id::kShape),
                audio::SyncOf(id::kSync)},
      .ways = audio::WaysOf<kSources, kRoutes>(
          {"env_tune", "lfo_tune", "velocity_tune", "env_level", "velocity_level"}),
      .kept = {id::kTune, id::kKeyTrack, id::kChoke, id::kVelocity, id::kLevel},
      .mend = MendLevels,
  };
  for (const char* level : id::kLevels) chances.spans.push_back({level, 0.0f, 0.9f, 2.0f});
  for (const auto& filter : id::kFilter) {
    chances.spans.push_back({filter.cutoff, 500.0f, 8000.0f});
    chances.spans.push_back({filter.resonance, 0.0f, 0.6f, 1.5f});
    chances.picks.push_back({filter.type, in_order({1, 3, 2, 1})});
    chances.picks.push_back({filter.slope, in_order({1, 2, 1})});
  }
  const auto shape = [&](const id::Contour& ids) {
    chances.spans.insert(chances.spans.end(), {{ids.attack, 0.0f, 0.03f, 4.0f},
                                               {ids.hold, 0.0f, 0.05f, 2.0f},
                                               {ids.decay, 0.04f, 1.2f},
                                               {ids.curve, 0.0f, 0.9f},
                                               {ids.gap, 0.008f, 0.12f},
                                               {ids.bounce, 0.7f, 1.0f}});
    // Mostly once, or else as a clap, a flam or a rattle.
    chances.picks.push_back({ids.hits, {{1, 10}, {2, 1}, {3, 1}, {4, 1}, {7, 0.5f}}});
  };
  for (const auto& ids : id::kContour) shape(ids);
  shape(id::kSpare);
  return chances;
}

}  // namespace trucks
