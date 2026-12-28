#ifndef DOMAINS_MEDIA_APPS_BILLIONAIRE_FACTORY_SOUNDS_H
#define DOMAINS_MEDIA_APPS_BILLIONAIRE_FACTORY_SOUNDS_H

#include <vector>

#include "domains/media/libs/audio/presets/presets.h"

namespace billionaire {

// The sounds Billionaire comes with, as differences from how it starts.
const std::vector<audio::FactorySound>& FactorySounds();

}  // namespace billionaire

#endif
