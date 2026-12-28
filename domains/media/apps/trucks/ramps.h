#ifndef DOMAINS_MEDIA_APPS_TRUCKS_RAMPS_H
#define DOMAINS_MEDIA_APPS_TRUCKS_RAMPS_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <functional>
#include <optional>
#include <vector>

#include "domains/media/apps/trucks/parameters.h"
#include "domains/media/apps/trucks/patch.h"
#include "domains/media/libs/audio/ui/backdrop.h"

namespace trucks {

// Since the last hit, written as it plays, or negative once it is over.
using Played = std::atomic<float>;

struct Paints {
  std::array<juce::Colour, kLayers> layers;
  juce::Colour envelope;
  juce::Colour line;  // Of the board, the floor and the times.
};

// The envelopes as skate ramps, as high as their layers are loud. A layer that is off is
// only an outline, and the spare envelope a line. A board rides the one that is `picked`
// for as long as a hit plays.
class Ramps final : public juce::Component, private juce::Timer {
 public:
  std::function<void(size_t)> on_pick;  // Of a layer, to edit.
  // Called with what to tell the player, and with nothing once that is over.
  std::function<void(const juce::String&)> on_hint = [](const juce::String&) {};

  // What it refers to must outlive it.
  Ramps(juce::AudioProcessorValueTreeState& state, const Played& played, const size_t& picked,
        const Paints& paints, audio::look::Backdrop& backdrop);

  // How long the floor is. Time goes as the square of how far along it is, as most of a
  // hit's shape is at its front.
  float seconds() const;
  // The top of a layer's ramp.
  juce::Point<float> Top(size_t layer, float seconds) const;
  // The one whose top is the next up.
  std::optional<size_t> LayerAt(juce::Point<int> at) const;

  bool hitTest(int x, int y) override { return LayerAt({x, y}).has_value(); }
  void mouseMove(const juce::MouseEvent& event) override;
  void mouseExit(const juce::MouseEvent&) override { on_hint({}); }
  void mouseDown(const juce::MouseEvent& event) override;
  void paint(juce::Graphics& g) override;

 private:
  void timerCallback() override;
  // The one a click picks: of those that coincide, the one after the picked one.
  std::optional<size_t> NextAt(juce::Point<int> at) const;
  // How far under the top of each ramp it is, for those it is on.
  std::array<std::optional<float>, kLayers> Under(juce::Point<int> at) const;
  juce::Rectangle<float> Park() const;  // All but the edges and the times.
  float Across(float at, float seconds) const;
  juce::Path Shape(const Contour& contour, float height, float seconds) const;
  void DrawTimes(juce::Graphics& g, float seconds) const;
  void DrawBoard(juce::Graphics& g, const Patch& patch, float seconds) const;

  const PatchReader reader_;
  const Played& played_;
  const size_t& picked_;
  const Paints& paints_;
  audio::look::Backdrop& backdrop_;
  // What the timer last saw.
  Patch seen_;
  float seen_played_ = -1.0f;
};

}  // namespace trucks

#endif
