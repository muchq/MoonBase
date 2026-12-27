#ifndef DOMAINS_MEDIA_APPS_MOONO_EDITOR_H
#define DOMAINS_MEDIA_APPS_MOONO_EDITOR_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <memory>

#include "domains/media/libs/audio/presets/presets.h"

namespace moono {

using audio::Presets;

// `lfo_phase` is where the LFO is in its cycle, 0..1, as the sound plays.
std::unique_ptr<juce::AudioProcessorEditor> CreateEditor(juce::AudioProcessor& processor,
                                                         juce::AudioProcessorValueTreeState& state,
                                                         Presets& presets,
                                                         const std::atomic<float>& lfo_phase);

}  // namespace moono

#endif
