#ifndef DOMAINS_MEDIA_APPS_MONOSYNTH_EDITOR_H
#define DOMAINS_MEDIA_APPS_MONOSYNTH_EDITOR_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

namespace monosynth {

std::unique_ptr<juce::AudioProcessorEditor> CreateEditor(juce::AudioProcessor& processor,
                                                         juce::AudioProcessorValueTreeState& state);

}  // namespace monosynth

#endif
