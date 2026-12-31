#ifndef DOMAINS_MEDIA_APPS_STUDIO_RULER_H
#define DOMAINS_MEDIA_APPS_STUDIO_RULER_H

#include <juce_gui_basics/juce_gui_basics.h>

#include "domains/media/libs/audio/ui/look.h"
#include "domains/media/libs/engine/timeline.h"

namespace studio {

// Where each tick of the song is, from left to right.
struct Ruler {
  static constexpr int kHeight = 3 * audio::look::kGrid;

  int x;                       // Where `left` is.
  double zoom = 16, left = 0;  // Pixels to a beat, and the first tick that shows.

  int XOf(double tick) const;
  double TickAt(int at) const { return left + static_cast<double>(at - x) / PerTick(); }
  double PerTick() const { return zoom / static_cast<double>(engine::kTicksPerBeat); }
  // The tick at `at` stays there.
  void ZoomAround(int at, double by, double farthest, double nearest);
};

// To the nearest line, or the last, of a grid that begins at each bar, and at the song for what is
// before it. One that is 0 is the beat of the time signature.
engine::Tick Snap(const engine::MeterMap& meters, double tick, engine::Tick grid = 0);
engine::Tick SnapBack(const engine::MeterMap& meters, double tick, engine::Tick grid);

// Over all that `g` shows of `area`.
void DrawGrid(juce::Graphics& g, const audio::look::Theme& theme, const engine::MeterMap& meters,
              const Ruler& ruler, juce::Rectangle<int> area, engine::Tick grid = 0);
void DrawNumbers(juce::Graphics& g, const audio::look::Theme& theme, const engine::MeterMap& meters,
                 const Ruler& ruler, juce::Rectangle<int> area);

// Shows where the song is, in red while it records.
class Line final : public juce::Component {
 public:
  static constexpr int kWidth = 2;

  Line() {
    setComponentID("line");
    setInterceptsMouseClicks(false, false);
  }
  void Record(bool on);

 private:
  void paint(juce::Graphics& g) override;

  bool records_ = false;
};

// What the player means by a turn of the wheel.
struct Turn {
  double zoom = 1, along = 0;  // The second in pixels, as is the third.
  int down = 0;
};
Turn TurnOf(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel);

inline constexpr int kShake = 4;  // Pixels that a click may move.
// Whether `x` is on the end of what is between these, to stretch it by.
bool OnEdge(int x, int start, int end);

}  // namespace studio

#endif
