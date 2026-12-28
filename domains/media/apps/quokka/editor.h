#ifndef DOMAINS_MEDIA_APPS_QUOKKA_EDITOR_H
#define DOMAINS_MEDIA_APPS_QUOKKA_EDITOR_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

#include "domains/media/apps/quokka/scene.h"
#include "domains/media/libs/audio/presets/presets.h"

namespace quokka {

// `meter` must outlive it.
std::unique_ptr<juce::AudioProcessorEditor> CreateEditor(juce::AudioProcessorValueTreeState& state,
                                                         audio::Presets& presets, Meter& meter);

}  // namespace quokka

#endif
