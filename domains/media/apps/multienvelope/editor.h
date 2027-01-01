#ifndef DOMAINS_MEDIA_APPS_MULTIENVELOPE_EDITOR_H
#define DOMAINS_MEDIA_APPS_MULTIENVELOPE_EDITOR_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <cstddef>
#include <memory>

#include "domains/media/apps/multienvelope/drawn.h"
#include "domains/media/apps/multienvelope/scene.h"
#include "domains/media/libs/audio/presets/presets.h"

namespace multienvelope {

// `picked` is the output whose controls show, which the next editor opens with. All of these
// must outlive it.
std::unique_ptr<juce::AudioProcessorEditor> CreateEditor(juce::AudioProcessorValueTreeState& state,
                                                         audio::Presets& presets, Drawn& drawn,
                                                         const Playing& playing, size_t& picked);

}  // namespace multienvelope

#endif
