#ifndef DOMAINS_MEDIA_APPS_TRUCKS_EDITOR_H
#define DOMAINS_MEDIA_APPS_TRUCKS_EDITOR_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

#include "domains/media/apps/trucks/ramps.h"
#include "domains/media/libs/audio/presets/presets.h"

namespace trucks {

// What it refers to must outlive it. `picked` is the layer to edit, for the next one to
// open where this one was.
std::unique_ptr<juce::AudioProcessorEditor> CreateEditor(juce::AudioProcessorValueTreeState& state,
                                                         audio::Presets& presets,
                                                         const Played& played, size_t& picked);

}  // namespace trucks

#endif
