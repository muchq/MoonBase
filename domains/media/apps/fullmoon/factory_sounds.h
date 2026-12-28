#ifndef DOMAINS_MEDIA_APPS_FULLMOON_FACTORY_SOUNDS_H
#define DOMAINS_MEDIA_APPS_FULLMOON_FACTORY_SOUNDS_H

#include <vector>

#include "domains/media/libs/audio/presets/presets.h"

namespace fullmoon {

// The sounds Fullmoon comes with, as differences from how it starts.
const std::vector<audio::FactorySound>& FactorySounds();

}  // namespace fullmoon

#endif
