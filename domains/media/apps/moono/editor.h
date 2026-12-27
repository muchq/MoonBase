#ifndef DOMAINS_MEDIA_APPS_MOONO_EDITOR_H
#define DOMAINS_MEDIA_APPS_MOONO_EDITOR_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

namespace moono {

std::unique_ptr<juce::AudioProcessorEditor> CreateEditor(juce::AudioProcessor& processor,
                                                         juce::AudioProcessorValueTreeState& state);

}  // namespace moono

#endif
