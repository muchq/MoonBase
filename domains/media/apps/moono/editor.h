#ifndef DOMAINS_MEDIA_APPS_MOONO_EDITOR_H
#define DOMAINS_MEDIA_APPS_MOONO_EDITOR_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

#include "domains/media/libs/audio/presets/presets.h"
#include "domains/media/libs/audio/ui/space.h"

namespace moono {

using audio::Presets;

// `moons` must outlive it.
std::unique_ptr<juce::AudioProcessorEditor> CreateEditor(juce::AudioProcessorValueTreeState& state,
                                                         Presets& presets,
                                                         const audio::Moons& moons);

}  // namespace moono

#endif
