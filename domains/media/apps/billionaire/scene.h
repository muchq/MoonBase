#ifndef DOMAINS_MEDIA_APPS_BILLIONAIRE_SCENE_H
#define DOMAINS_MEDIA_APPS_BILLIONAIRE_SCENE_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <optional>

#include "domains/media/apps/billionaire/patch.h"
#include "domains/media/libs/audio/ui/backdrop.h"
#include "domains/media/libs/audio/ui/look.h"

namespace billionaire {

// How far up each operator's envelope is, 0..1, written as the sound plays.
using Light = std::array<std::atomic<float>, kOperators>;

// Where a picture of an algorithm puts its operators, as its name reads: whatever
// is heard is at the right, at 0, and each modulator a step to the left of what it
// modulates. Up and down, they are a step apart, about a middle of 0.
std::array<juce::Point<float>, kOperators> Chart(const Algorithm& algorithm);

// And where they are in the middle of an area, this far apart.
inline constexpr juce::Point<float> kApart{19.0f * audio::look::kGrid, 6.5f * audio::look::kGrid};
std::array<juce::Point<float>, kOperators> Places(const Algorithm& algorithm,
                                                  juce::Rectangle<float> area,
                                                  juce::Point<float> apart = kApart);

// What every open editor shares.
struct Art {
  juce::Colour lfo{0xffff8a5c};
  juce::Colour lfo_text{0xffffaa84};
  juce::Colour second_lfo{0xff9cc4d8};
  juce::Colour wave{0x70ffa82e};
  audio::look::Backdrop panel{audio::look::kRust};
};

struct SceneEvents {
  std::function<void(size_t)> on_pick;               // Of an operator, to edit.
  std::function<void(const juce::String&)> on_hint;  // Empty once the mouse has gone.
};

class Scene : public juce::Component {
 public:
  virtual std::optional<size_t> OperatorAt(juce::Point<int> at) const = 0;
};

// The operators as balls, joined as the algorithm joins them, over two cycles of the
// wave they make. A ball is as big as its operator's level, which dragging it up or
// down sets, and shines as its envelope opens. A dot in an LFO's colour says that it moves
// something of that operator's. The one that is `picked` has a ring.
//
// What it refers to must outlive it.
std::unique_ptr<Scene> CreateScene(juce::AudioProcessorValueTreeState& state, const Light& light,
                                   const size_t& picked, const Art& art, SceneEvents events);

}  // namespace billionaire

#endif
