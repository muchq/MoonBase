#ifndef DOMAINS_MEDIA_APPS_MULTIENVELOPE_SCENE_H
#define DOMAINS_MEDIA_APPS_MULTIENVELOPE_SCENE_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <functional>
#include <vector>

#include "domains/media/apps/multienvelope/bank.h"
#include "domains/media/apps/multienvelope/drawn.h"
#include "domains/media/apps/multienvelope/parameters.h"
#include "domains/media/apps/multienvelope/shape.h"
#include "domains/media/libs/audio/ui/space.h"

namespace multienvelope {

// What the editor shows of it playing. The audio thread writes, and any other reads.
struct Playing {
  std::array<std::atomic<float>, kOutputs> level{};  // As it went out.
  // How far an envelope is through its shape, as Envelope::place, and an LFO through its cycle.
  std::array<std::atomic<float>, kOutputs> place{};
};

// The shape of the output that is `picked`, over a row of tiles: one for each output, with its
// last four seconds. A click on a tile picks it.
//
// The shape is there to be dragged. An ADSR's corners set its times and its sustain, and a drag
// on a stretch between them bends it. A custom shape takes a point wherever it is clicked,
// moves one that is dragged, bends a stretch that is, and drops a point that is double-clicked.
// A click on a point of an envelope makes it the one it holds at. With Shift held, a drag draws
// over whatever was there. An LFO with no shape to draw, such as a random one, shows its last
// four seconds instead.
class Scene final : public juce::Component, private juce::Timer {
 public:
  std::function<void(size_t)> on_pick = [](size_t) {};
  // Called with what to tell the player, and with nothing once that is over.
  std::function<void(const juce::String&)> on_hint = [](const juce::String&) {};

  // All of these must outlive it.
  Scene(juce::AudioProcessorValueTreeState& state, Drawn& drawn, const Playing& playing,
        const size_t& picked, const audio::Space& space);
  // Ends a drag that is still going.
  ~Scene() override;

  // Takes the levels and moves on by a frame.
  void timerCallback() override;

  // Where things are.
  juce::Rectangle<float> Tile(size_t output) const;
  juce::Rectangle<float> Plot() const;
  // What is in the plot, from left to right: the drawn shape as it is, an ADSR with a third of
  // the width for each of its times, or nothing for an LFO that has none.
  Shape Shown() const;
  // Whether that is one to add points to.
  bool Drawable() const;
  // A place in the shape, in the plot, and the other way.
  juce::Point<float> Spot(float x, float y) const;
  juce::Point<float> PlaceOf(juce::Point<float> at) const;
  juce::Point<float> SpotOf(int point) const {
    const auto shown = Shown();
    return Spot(shown[point].x, shown[point].y);
  }
  // Where the light on the shape is, or nothing while it rests.
  std::optional<juce::Point<float>> Light() const;

  void mouseMove(const juce::MouseEvent& event) override;
  void mouseExit(const juce::MouseEvent&) override { on_hint({}); }
  void mouseDown(const juce::MouseEvent& event) override;
  void mouseDrag(const juce::MouseEvent& event) override;
  void mouseUp(const juce::MouseEvent& event) override;
  void mouseDoubleClick(const juce::MouseEvent& event) override;
  void paint(juce::Graphics& g) override;

 private:
  static constexpr int kFrames = 120;

  // What of the shape is at a place.
  struct Part {
    enum class What { kNothing, kPoint, kStretch } what = What::kNothing;
    int index = 0;  // Of the point, or the one a stretch starts at.
  };
  Part Under(juce::Point<float> at) const;
  juce::String HintFor(const Part& part) const;

  // A parameter a drag is setting, and where it started, 0..1.
  struct Held {
    juce::RangedAudioParameter* parameter;
    float start;
  };
  void Hold(const char* id);
  void LetGo();
  // The parameters an ADSR's part sets: across, then up. Null for neither.
  std::array<const char*, 2> SetBy(const Part& part) const;

  bool Envelope() const { return picked_ < kEnvelopes; }
  // One cycle of an LFO's wave, or nothing for one that never repeats.
  std::vector<float> Cycle(const LfoSettings& lfo) const;
  // How high a level is drawn, 0..1.
  float Height(size_t output, float level) const;
  juce::Path Curve(const Shape& shape) const;
  void DrawPlot(juce::Graphics& g) const;
  void DrawTile(juce::Graphics& g, size_t output) const;
  juce::Path History(size_t output, juce::Rectangle<float> box) const;

  juce::AudioProcessorValueTreeState& state_;
  Drawn& drawn_;
  const Playing& playing_;
  const size_t& picked_;
  const audio::Space& space_;
  const PatchReader reader_;

  // What the timer last saw.
  Patch patch_;
  Shapes shapes_;
  size_t seen_picked_;
  std::array<float, kOutputs> places_{};
  std::array<std::array<float, kFrames>, kOutputs> past_{};  // The last one newest.

  // A drag: of what, from where, and whether the mouse has moved since.
  Part grabbed_;
  juce::Point<float> from_;
  float bend_ = 0.0f;  // As it began.
  std::vector<Held> held_;
  bool drawing_ = false;
  bool moved_ = false;
  Shape before_clicks_;  // The shape as the first of two clicks found it.
};

}  // namespace multienvelope

#endif
