#ifndef DOMAINS_MEDIA_APPS_TRUCKS_FACTORY_SOUNDS_H
#define DOMAINS_MEDIA_APPS_TRUCKS_FACTORY_SOUNDS_H

#include <vector>

#include "domains/media/libs/audio/presets/presets.h"

namespace trucks {

// The sounds Trucks comes with, as differences from how it starts.
const std::vector<audio::FactorySound>& FactorySounds();

}  // namespace trucks

#endif
