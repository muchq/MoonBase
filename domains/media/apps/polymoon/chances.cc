#include "domains/media/apps/polymoon/chances.h"

#include <array>

#include "domains/media/apps/polymoon/patch.h"
#include "domains/media/libs/audio/plugin/chances.h"
#include "domains/media/libs/audio/plugin/fx.h"

namespace polymoon {
namespace {

constexpr std::array kDiced{kLfo, kEnvelope, kSecondEnvelope};
constexpr std::array kPlayed{kVelocity, kWheel};
static_assert(kDiced.size() + kPlayed.size() == kSources.size());

}  // namespace

audio::Chances NewSounds() {
  const auto in_order = audio::Chances::InOrder;
  return {
      .spans = {{id::kFirstLevel, 0.7f, 1.0f},
                {id::kSecondLevel, 0.0f, 1.0f},
                {id::kNoiseLevel, 0.0f, 0.5f, 3.0f},
                {id::kDetune, 4.0f, 30.0f},
                {id::kWidth, 0.5f, 0.9f},
                {id::kCutoff, 450.0f, 6000.0f},
                {id::kResonance, 0.0f, 0.65f, 1.5f},
                {id::kKeyTrack, 0.5f, 1.0f},
                {id::kDrive, 0.0f, 12.0f, 2.0f},
                {id::kSpread, 0.0f, 1.0f},
                {id::kStereo, 0.0f, 1.0f},
                {id::kAttack, 0.001f, 0.3f, 3.0f},
                {id::kDecay, 0.2f, 2.0f},
                {id::kSustain, 0.0f, 1.0f},
                {id::kRelease, 0.05f, 2.0f},
                {id::kSecondAttack, 0.001f, 0.5f, 3.0f},
                {id::kSecondDecay, 0.08f, 2.0f},
                {id::kSecondSustain, 0.0f, 1.0f, 2.0f},
                {id::kSecondRelease, 0.05f, 2.0f},
                {id::kRate, 0.1f, 9.0f}},
      .picks =
          {{id::kWave, in_order({3, 2, 1})},
           {id::kSecondWave, in_order({3, 2, 1})},
           // Beating with the first, or a plain interval from it.
           {id::kInterval,
            {{0.0f, 1}, {0.05f, 4}, {0.1f, 4}, {-12.0f, 3}, {12.0f, 3}, {7.0f, 2}, {-24.0f, 1}}},
           audio::UnisonOf(id::kUnison),
           {id::kFilterType, in_order({6, 1, 1, 1})},
           {id::kFilterSlope, in_order({1, 2, 1})},
           audio::ShapeOf(id::kShape),
           audio::SyncOf(id::kSync)},
      .ways = audio::WaysOf<kDiced, kRoutes>({"envelope_tune", "envelope_2_tune", "envelope_level",
                                              "envelope_2_level", "envelope_interval",
                                              "envelope_2_interval"}),
      .kept = audio::WithFx(audio::Keeping<kPlayed, kRoutes>(
          {id::kRetrigger, id::kTune, id::kGlide, id::kLevel, id::kVelocity})),
      .mend =
          [](audio::Sound& sound) {
            audio::OpenFilter(sound, static_cast<FilterType>(sound[id::kFilterType]));
          },
  };
}

}  // namespace polymoon
