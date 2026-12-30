#include "domains/media/apps/magpie/chances.h"

#include <algorithm>
#include <array>

#include "domains/media/apps/magpie/patch.h"
#include "domains/media/libs/audio/plugin/chances.h"

namespace magpie {
namespace {

constexpr std::array kDiced{kEnvelope};
constexpr std::array kPlayed{kVelocity, kWheel};
static_assert(kDiced.size() + kPlayed.size() == kSources.size());

}  // namespace

audio::Chances NewSounds() {
  const auto in_order = audio::Chances::InOrder;
  return {
      .spans = {{id::kCutoff, 600.0f, 18000.0f},
                {id::kResonance, 0.0f, 0.6f, 1.5f},
                {id::kDrive, 0.0f, 14.0f, 2.0f},
                {id::kAttack, 0.001f, 0.15f, 3.0f},
                {id::kDecay, 0.2f, 2.0f},
                {id::kSustain, 0.2f, 1.0f},
                {id::kRelease, 0.05f, 1.0f},
                {id::kEcho, 0.0f, 0.6f, 1.5f},
                {id::kEchoTime, 0.06f, 0.5f},
                {id::kEchoFeedback, 0.1f, 0.55f},
                {id::kReverb, 0.0f, 0.6f, 1.5f},
                {id::kReverbSize, 4.0f, 30.0f},
                {id::kReverbDecay, 0.4f, 4.0f, 1.5f}},
      // A band-pass could leave out all there is in a recording.
      .picks = {{id::kFilterType, in_order({6, 1, 0, 1})}},
      .ways = audio::WaysOf<kDiced, kRoutes>({"envelope_tune", "envelope_level"}),
      .kept = audio::Keeping<kPlayed, kRoutes>({id::kTune, id::kStart, id::kEnd, id::kLoop,
                                                id::kLoopStart, id::kLevel, id::kVelocity,
                                                id::kEchoSync}),
      .mend =
          [](audio::Sound& sound) {
            const auto type = static_cast<FilterType>(sound[id::kFilterType]);
            audio::OpenFilter(sound, type);
            // And one low note could be all there is.
            if (type == FilterType::kHighPass)
              sound[id::kCutoff] = std::min(sound[id::kCutoff], 120.0f);
          },
  };
}

}  // namespace magpie
