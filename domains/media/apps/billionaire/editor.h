#ifndef DOMAINS_MEDIA_APPS_BILLIONAIRE_EDITOR_H
#define DOMAINS_MEDIA_APPS_BILLIONAIRE_EDITOR_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

#include "domains/media/apps/billionaire/scene.h"
#include "domains/media/libs/audio/presets/presets.h"

namespace billionaire {

using audio::Presets;

// What it refers to must outlive it. `picked` is the operator to edit, for the next one to
// open where this one was.
std::unique_ptr<juce::AudioProcessorEditor> CreateEditor(juce::AudioProcessorValueTreeState& state,
                                                         Presets& presets, const Light& light,
                                                         size_t& picked);

}  // namespace billionaire

#endif
