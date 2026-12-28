#include "domains/media/apps/moonroof/factory_sounds.h"

#include "domains/media/apps/moonroof/parameters.h"

namespace moonroof {

const std::vector<audio::FactorySound>& FactorySounds() {
  static const std::vector<audio::FactorySound> kSounds{
      {"Init", {}},
      {"Catch the Peaks", {{id::kThreshold, -3.0f}}},
      {"Streaming", {{id::kThreshold, -6.0f}}},
      {"Loud", {{id::kThreshold, -9.0f}, {id::kCeiling, -0.5f}}},
      {"Drum Bus",
       {{id::kThreshold, -8.0f}, {id::kCeiling, -2.0f}, {id::kMode, 1}, {id::kRelease, 0.03f}}},
      {"Slow and Smooth", {{id::kThreshold, -6.0f}, {id::kMode, 1}, {id::kRelease, 0.6f}}},
  };
  return kSounds;
}

}  // namespace moonroof
