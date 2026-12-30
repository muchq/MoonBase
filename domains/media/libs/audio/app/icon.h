#ifndef DOMAINS_MEDIA_LIBS_AUDIO_APP_ICON_H
#define DOMAINS_MEDIA_LIBS_AUDIO_APP_ICON_H

#include "domains/media/libs/audio/ui/editor.h"

namespace audio {

// A synth's mark on its own material, this many pixels across.
juce::Image IconOf(const Editor& editor, int size);

}  // namespace audio

#endif
