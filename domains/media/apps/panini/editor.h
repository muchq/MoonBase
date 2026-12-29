#ifndef DOMAINS_MEDIA_APPS_GALAH_EDITOR_H
#define DOMAINS_MEDIA_APPS_GALAH_EDITOR_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

#include "domains/media/libs/audio/dsp/spectrum.h"
#include "domains/media/libs/audio/presets/presets.h"

namespace galah {

// `recent` must outlive it.
std::unique_ptr<juce::AudioProcessorEditor> CreateEditor(juce::AudioProcessorValueTreeState& state,
                                                         audio::Presets& presets,
                                                         const audio::Recent& recent);

}  // namespace galah

#endif
