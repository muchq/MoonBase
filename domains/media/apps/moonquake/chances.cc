#include "domains/media/apps/moonquake/chances.h"

#include "domains/media/apps/moonquake/parameters.h"

namespace moonquake {

audio::Chances NewSounds() {
  const auto in_order = audio::Chances::InOrder;
  return {
      .spans = {{id::kDrop, 12.0f, 60.0f},
                {id::kDropTime, 0.03f, 0.3f},
                {id::kDropCurve, 0.2f, 0.9f},
                {id::kTail, -4.0f, 1.0f},
                {id::kHarmonics, 0.0f, 0.6f, 2.0f},
                {id::kAttack, 0.0f, 0.01f, 3.0f},
                {id::kHold, 0.0f, 0.15f},
                {id::kDecay, 0.12f, 1.2f},
                {id::kDecayCurve, 0.0f, 0.8f},
                {id::kClick, 0.0f, 0.8f},
                {id::kClickTone, 800.0f, 8000.0f},
                {id::kClickDecay, 0.002f, 0.04f},
                {id::kDrive, 0.0f, 18.0f},
                {id::kDipTime, 0.0f, 0.12f, 2.0f},
                {id::kStart, 0.4f, 1.0f},
                {id::kDipLevel, 0.0f, 0.4f},
                {id::kRise, 0.02f, 0.15f}},
      .picks = {{id::kHarmonicsType, in_order({2, 1, 1})},
                {id::kClickType, in_order({1, 1})},
                {id::kDriveType, in_order({3, 2, 1})}},
      // The pitch stays in tune with the song.
      .kept = {id::kTune, id::kKeyTrack, id::kVelocity, id::kLevel},
      // Most kicks have no dip.
      .mend =
          [](audio::Sound& sound) {
            if (sound[id::kDipTime] < 0.03f) sound[id::kDipTime] = 0.0f;
          },
  };
}

}  // namespace moonquake
