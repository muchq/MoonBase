#ifndef DOMAINS_MEDIA_APPS_MAGPIE_CHANCES_H
#define DOMAINS_MEDIA_APPS_MAGPIE_CHANCES_H

#include "domains/media/libs/audio/presets/randomize.h"

namespace magpie {

// Where a new sound may land. The recording, and which of it plays, are the player's.
audio::Chances NewSounds();

}  // namespace magpie

#endif
