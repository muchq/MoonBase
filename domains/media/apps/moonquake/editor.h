#ifndef DOMAINS_MEDIA_APPS_MOONQUAKE_EDITOR_H
#define DOMAINS_MEDIA_APPS_MOONQUAKE_EDITOR_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

#include "domains/media/apps/moonquake/scope.h"
#include "domains/media/libs/audio/presets/presets.h"

namespace moonquake {

extern const Inks kInks;

// `struck` must outlive it.
std::unique_ptr<juce::AudioProcessorEditor> CreateEditor(juce::AudioProcessorValueTreeState& state,
                                                         audio::Presets& presets,
                                                         const Struck& struck);

}  // namespace moonquake

#endif
