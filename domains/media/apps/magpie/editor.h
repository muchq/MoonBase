#ifndef DOMAINS_MEDIA_APPS_MAGPIE_EDITOR_H
#define DOMAINS_MEDIA_APPS_MAGPIE_EDITOR_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

#include "domains/media/apps/magpie/deck.h"
#include "domains/media/libs/audio/presets/presets.h"

namespace magpie {

// All of these must outlive it.
std::unique_ptr<juce::AudioProcessorEditor> CreateEditor(juce::AudioProcessorValueTreeState& state,
                                                         audio::Presets& presets, Deck& deck);

}  // namespace magpie

#endif
