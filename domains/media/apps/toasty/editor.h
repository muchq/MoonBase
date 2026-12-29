#ifndef DOMAINS_MEDIA_APPS_TOASTY_EDITOR_H
#define DOMAINS_MEDIA_APPS_TOASTY_EDITOR_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

#include "domains/media/apps/toasty/scene.h"
#include "domains/media/libs/audio/presets/presets.h"

namespace toasty {

// `meter` must outlive it.
std::unique_ptr<juce::AudioProcessorEditor> CreateEditor(juce::AudioProcessorValueTreeState& state,
                                                         audio::Presets& presets, Meter& meter);

}  // namespace toasty

#endif
