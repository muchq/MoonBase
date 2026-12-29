#ifndef DOMAINS_MEDIA_APPS_PANINI_EDITOR_H
#define DOMAINS_MEDIA_APPS_PANINI_EDITOR_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

#include "domains/media/apps/panini/parameters.h"
#include "domains/media/libs/audio/dsp/spectrum.h"
#include "domains/media/libs/audio/presets/presets.h"

namespace panini {

// `recent` and `moves` must outlive it.
std::unique_ptr<juce::AudioProcessorEditor> CreateEditor(juce::AudioProcessorValueTreeState& state,
                                                         audio::Presets& presets,
                                                         const audio::Recent& recent,
                                                         const Moves& moves);

}  // namespace panini

#endif
