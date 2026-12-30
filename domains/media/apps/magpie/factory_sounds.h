#ifndef DOMAINS_MEDIA_APPS_MAGPIE_FACTORY_SOUNDS_H
#define DOMAINS_MEDIA_APPS_MAGPIE_FACTORY_SOUNDS_H

#include <vector>

#include "domains/media/libs/audio/presets/presets.h"

namespace magpie {

// What Magpie comes with, as differences from how it starts. Each is something to do to whatever
// recording is there.
const std::vector<audio::FactorySound>& FactorySounds();

}  // namespace magpie

#endif
