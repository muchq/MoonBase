#include "domains/media/libs/audio/ui/brand.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace audio {
namespace {

using look::kGrid;

constexpr int kMarkSide = 3 * kGrid;
constexpr int kTextLeft = kMarkSide + kGrid;
constexpr int kLine = 2 * kGrid;

// The part of a disc of radius 1 that is lit, from the left.
juce::Path Lit(float lit) {
  constexpr float kPi = juce::MathConstants<float>::pi;
  constexpr int kSteps = 24;
  juce::Path path;
  path.addCentredArc(0.0f, 0.0f, 1.0f, 1.0f, 0.0f, kPi, 2.0f * kPi, true);
  // Back down along the edge of the shadow.
  for (int i = 1; i <= kSteps; ++i) {
    const float angle = kPi * static_cast<float>(i) / kSteps;
    path.lineTo((2.0f * lit - 1.0f) * std::sin(angle), -std::cos(angle));
  }
  path.closeSubPath();
  return path;
}

}  // namespace

Sketch Phases(std::vector<Moon> moons) {
  return [moons = std::move(moons)](juce::Graphics& g, juce::Rectangle<int> area) {
    const auto box = area.toFloat();
    for (const Moon& moon : moons) {
      const auto centre = box.getRelativePoint(moon.centre.x, moon.centre.y);
      const float radius = moon.radius * box.getWidth();
      g.setOpacity(0.28f);
      g.fillEllipse(juce::Rectangle<float>(2.0f * radius, 2.0f * radius).withCentre(centre));
      g.setOpacity(1.0f);
      g.fillPath(Lit(moon.lit), juce::AffineTransform::rotation(juce::degreesToRadians(26.0f))
                                    .scaled(radius)
                                    .translated(centre));
    }
  };
}

Brand::Brand(const juce::String& name, Sketch mark) : name_(name), mark_(std::move(mark)) {
  setComponentID("brand");
  setTitle(name + " by " + kMaker);
  setInterceptsMouseClicks(false, false);
  const auto width = [](const juce::String& text) {
    return juce::GlyphArrangement::getStringWidth(juce::Font(look::Type()), text);
  };
  const int text = static_cast<int>(std::ceil(std::max(width(name), width(kMaker))));
  setSize((kTextLeft + text + kGrid - 1) / kGrid * kGrid, kHeight);
}

juce::Rectangle<int> Brand::Mark() { return {0, (kHeight - kMarkSide) / 2, kMarkSide, kMarkSide}; }

juce::Rectangle<int> Brand::Name() const {
  return {kTextLeft, kHeight / 2 - kLine, getWidth() - kTextLeft, kLine};
}

juce::Rectangle<int> Brand::Maker() const { return Name().translated(0, kLine); }

void Brand::paint(juce::Graphics& g) {
  const auto& theme = look::ThemeOf(*this);
  g.setColour(theme.ink);
  mark_(g, Mark());
  g.setFont(look::Type());
  g.drawText(name_, Name(), juce::Justification::centredLeft, false);
  g.setColour(Quiet(theme));
  g.drawText(kMaker, Maker(), juce::Justification::centredLeft, false);
}

}  // namespace audio
