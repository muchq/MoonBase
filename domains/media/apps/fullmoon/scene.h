#ifndef DOMAINS_MEDIA_APPS_FULLMOON_SCENE_H
#define DOMAINS_MEDIA_APPS_FULLMOON_SCENE_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <memory>

#include "domains/media/apps/fullmoon/patch.h"
#include "domains/media/libs/audio/ui/space.h"

namespace fullmoon {

// How far up each operator's envelope is, 0..1, written as the sound plays.
using Light = std::array<std::atomic<float>, kOperators>;

// Where a picture of an algorithm puts its operators, as its name reads: whatever
// is heard is at the right, at 0, and each modulator a step to the left of what it
// modulates. Up and down, they are a step apart, about a middle of 0.
std::array<juce::Point<float>, kOperators> Chart(const Algorithm& algorithm);

// The operators as moons, joined as the algorithm joins them, over two cycles of the
// wave they make. A moon is as big as its operator's level, which dragging it up or
// down sets, and shines as its envelope opens.
//
// `light` and `art` must outlive it.
std::unique_ptr<juce::Component> CreateScene(juce::AudioProcessorValueTreeState& state,
                                             const Light& light, const audio::Moonlight& art);

}  // namespace fullmoon

#endif
