#ifndef DOMAINS_MEDIA_LIBS_AUDIO_APP_ICON_H
#define DOMAINS_MEDIA_LIBS_AUDIO_APP_ICON_H

#include "domains/media/libs/audio/ui/backdrop.h"
#include "domains/media/libs/audio/ui/controls.h"

namespace audio {

// A mark on its own material, this many pixels across.
juce::Image IconOf(look::Backdrop& backdrop, const Sketch& mark, int size);

}  // namespace audio

#endif
