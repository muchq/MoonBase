#include "domains/media/apps/billionaire/chances.h"

#include <algorithm>

#include "domains/media/apps/billionaire/patch.h"
#include "domains/media/libs/audio/plugin/chances.h"
#include "domains/media/libs/audio/plugin/fx.h"

namespace billionaire {
namespace {

audio::FilterType TypeOf(FilterChoice choice) {
  // They are in the same order, after Off.
  return static_cast<audio::FilterType>(static_cast<int>(choice) - 1);
}

// An operator's level is how loud it is if it is heard, or else how bright it makes
// another, so which it is decides where its settings should be.
void MendOperators(audio::Sound& sound) {
  const auto& wiring = kAlgorithms[static_cast<size_t>(sound[id::kAlgorithm])];
  for (size_t i = 0; i < kOperators; ++i) {
    float& level = sound[id::kOperator[i].level];
    if (wiring.heard[i]) level = 0.75f + 0.35f * level;
  }
  // The first is heard in every algorithm, so the note is there under anything else.
  sound[id::kOperator[0].coarse] = std::min(sound[id::kOperator[0].coarse], 2.0f);
}

}  // namespace

audio::Chances NewSounds() {
  const auto in_order = audio::Chances::InOrder;
  audio::Chances chances{
      .spans = {{id::kFeedback, 0.0f, 0.5f, 2.0f},
                {id::kCutoff, 800.0f, 8000.0f},
                {id::kResonance, 0.0f, 0.6f, 1.5f},
                {id::kDrive, 0.0f, 12.0f, 2.0f},
                {id::kKeyTrack, 0.5f, 1.0f},
                {id::kDistortion, 0.0f, 0.6f, 3.0f},
                {id::kTone, 1500.0f, 12000.0f},
                {id::kSpread, 0.0f, 1.0f}},
      .picks = {{id::kAlgorithm, in_order({1, 1, 1, 1, 1, 1, 1, 1, 1})},
                {id::kFilterType, in_order({3, 4, 1, 1, 1})},
                {id::kFilterSlope, in_order({1, 1})},
                {id::kCleanSub, in_order({3, 1})}},
      .ways = audio::WaysOf<kSources, kRoutes>({"lfo_ratio_1", "lfo_2_ratio_1", "lfo_ratio_2",
                                                "lfo_2_ratio_2", "lfo_ratio_3", "lfo_2_ratio_3",
                                                "lfo_ratio_4", "lfo_2_ratio_4"}),
      .kept = audio::WithFx({id::kTune, id::kVoiceMode, id::kGlide, id::kVelocity, id::kLevel}),
      .mend =
          [](audio::Sound& sound) {
            MendOperators(sound);
            const auto filter = static_cast<FilterChoice>(sound[id::kFilterType]);
            if (filter != FilterChoice::kOff) audio::OpenFilter(sound, TypeOf(filter));
          },
  };
  for (const auto& op : id::kOperator) {
    chances.spans.insert(chances.spans.end(), {{op.fine, 0.0f, 0.01f, 3.0f},
                                               {op.level, 0.0f, 0.7f},
                                               {op.attack, 0.001f, 0.3f, 3.0f},
                                               {op.decay, 0.2f, 3.0f},
                                               {op.sustain, 0.0f, 1.0f},
                                               {op.release, 0.05f, 2.0f}});
    chances.picks.push_back({op.wave, in_order({8, 1, 1, 1, 1})});
    chances.picks.push_back({op.coarse,
                             {{0, 1},
                              {1, 6},
                              {2, 4},
                              {3, 3},
                              {4, 2},
                              {5, 1},
                              {6, 1},
                              {7, 1},
                              {9, 0.5f},
                              {11, 0.5f},
                              {14, 0.5f}}});
  }
  for (const auto& swing : id::kSwing) {
    chances.spans.push_back({swing.rate, 0.1f, 9.0f});
    chances.picks.push_back(audio::ShapeOf(swing.shape));
    chances.picks.push_back(audio::SyncOf(swing.sync));
    chances.picks.push_back({swing.run, in_order({2, 1, 1})});
  }
  return chances;
}

}  // namespace billionaire
