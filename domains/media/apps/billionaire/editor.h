#ifndef DOMAINS_MEDIA_APPS_BILLIONAIRE_EDITOR_H
#define DOMAINS_MEDIA_APPS_BILLIONAIRE_EDITOR_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

#include "domains/media/apps/billionaire/scene.h"
#include "domains/media/libs/audio/presets/presets.h"

namespace billionaire {

using audio::Presets;

// `light` must outlive it.
std::unique_ptr<juce::AudioProcessorEditor> CreateEditor(juce::AudioProcessorValueTreeState& state,
                                                         Presets& presets, const Light& light);

}  // namespace billionaire

#endif
