#ifndef DOMAINS_MEDIA_APPS_HOPSCOTCH_EDITOR_H
#define DOMAINS_MEDIA_APPS_HOPSCOTCH_EDITOR_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

#include "domains/media/apps/hopscotch/scene.h"
#include "domains/media/libs/audio/presets/presets.h"

namespace hopscotch {

// `meter` must outlive it.
std::unique_ptr<juce::AudioProcessorEditor> CreateEditor(juce::AudioProcessorValueTreeState& state,
                                                         audio::Presets& presets, Meter& meter);

}  // namespace hopscotch

#endif
