#include "domains/media/apps/studio/ruler.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace studio {
namespace {

using audio::look::kGrid;

constexpr double kWheel = 256;            // Pixels, for all of one turn.
constexpr int kFewestPixels = 5 * kGrid;  // From one number to the next.

engine::Tick StepOf(const engine::MeterMap& meters, engine::Tick tick, engine::Tick grid) {
  return grid > 0 ? grid : engine::MeterMap::TicksPerBeat(meters.At(tick));
}

// Calls `with` with each bar that shows, up to `right`.
template <typename With>
void ForEachBar(const engine::MeterMap& meters, const Ruler& ruler, int right, With with) {
  const double last = ruler.TickAt(right);
  for (auto bar = meters.BarAt(static_cast<engine::Tick>(ruler.left));
       static_cast<double>(bar.start) < last; bar = meters.BarAt(bar.end))
    with(bar);
}

}  // namespace

int Ruler::XOf(double tick) const {
  // Far away it is only somewhere out of sight.
  constexpr double kFar = 1e6;
  return x + static_cast<int>(std::lround(std::clamp((tick - left) * PerTick(), -kFar, kFar)));
}

void Ruler::ZoomAround(int at, double by, double farthest, double nearest) {
  const double tick = TickAt(at);
  zoom = std::clamp(zoom * by, farthest, nearest);
  left += tick - TickAt(at);
}

engine::Tick Snap(const engine::MeterMap& meters, double tick, engine::Tick grid) {
  const auto at = static_cast<engine::Tick>(std::floor(tick));
  const auto step = StepOf(meters, at, grid);
  if (at < 0) return SnapBack(meters, static_cast<double>(at + step / 2), grid);
  const auto bar = meters.BarAt(at);
  return std::min(bar.start + (at - bar.start + step / 2) / step * step, bar.end);
}

engine::Tick SnapBack(const engine::MeterMap& meters, double tick, engine::Tick grid) {
  const auto at = static_cast<engine::Tick>(std::floor(tick));
  const auto step = StepOf(meters, at, grid);
  if (at < 0) return (at - step + 1) / step * step;
  const auto start = meters.BarAt(at).start;
  return start + (at - start) / step * step;
}

void DrawGrid(juce::Graphics& g, const audio::look::Theme& theme, const engine::MeterMap& meters,
              const Ruler& ruler, juce::Rectangle<int> area, engine::Tick grid) {
  int drawn = area.getX() - 2 * kGrid;  // Where the last bar is.
  ForEachBar(meters, ruler, area.getRight(), [&](const engine::MeterMap::Bar& bar) {
    const int x = ruler.XOf(static_cast<double>(bar.start));
    const auto step = StepOf(meters, bar.start, grid);
    g.setColour(theme.muted.withAlpha(0.35f));
    if (x >= drawn + kGrid) g.fillRect(area.withX(drawn = x).withWidth(1));
    g.setColour(theme.muted.withAlpha(0.12f));
    if (ruler.PerTick() * static_cast<double>(step) < kGrid) return;
    for (engine::Tick at = bar.start + step; at < bar.end; at += step)
      g.fillRect(area.withX(ruler.XOf(static_cast<double>(at))).withWidth(1));
  });
}

void DrawNumbers(juce::Graphics& g, const audio::look::Theme& theme, const engine::MeterMap& meters,
                 const Ruler& ruler, juce::Rectangle<int> area) {
  int drawn = area.getX() - 2 * kFewestPixels;  // Where the last one is.
  g.setColour(theme.muted);
  ForEachBar(meters, ruler, area.getRight(), [&](const engine::MeterMap::Bar& bar) {
    const int x = ruler.XOf(static_cast<double>(bar.start));
    if (x < drawn + kFewestPixels) return;
    drawn = x;
    g.drawText(juce::String(bar.number), area.withX(x + 3).withWidth(kFewestPixels),
               juce::Justification::centredLeft, false);
    g.fillRect(area.withX(x).withWidth(1).withTrimmedTop(area.getHeight() / 2));
  });
}

void Line::Record(bool on) {
  if (std::exchange(records_, on) != on) repaint();
}

void Line::paint(juce::Graphics& g) {
  const auto& theme = audio::look::ThemeOf(*this);
  g.fillAll(records_ ? theme.caps[0] : theme.ink);
}

Turn TurnOf(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel) {
  if (event.mods.isCommandDown()) return {.zoom = std::exp2(wheel.deltaY)};
  const double x = wheel.deltaX * -kWheel, y = wheel.deltaY * -kWheel;
  if (event.mods.isShiftDown() && wheel.deltaX == 0.0f) return {.along = y};
  return {.along = x, .down = static_cast<int>(std::lround(y))};
}

bool OnEdge(int x, int start, int end) {
  return x >= end - std::min(kGrid, (end - start) / 3);  // Or a short one couldn't be moved.
}

}  // namespace studio
