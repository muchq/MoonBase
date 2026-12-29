#include "domains/media/apps/panini/poster.h"

#include <algorithm>
#include <cmath>

#include "domains/media/apps/panini/colours.h"

namespace panini {
namespace {

// How far it is pressed: down at once, held, and slowly up again.
float Pressed(float poked) {
  const auto ease = [](float x) {
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
  };
  return ease(poked / 0.3f) * (1.0f - ease((poked - 0.9f) / 0.9f));
}

// Of the curve in the mark, in fractions of its width.
constexpr float kPeak = 0.58f;
float Bump(float along, float peak) {
  const float x = (along - peak) / 0.17f;
  return std::exp(-x * x);
}

}  // namespace

audio::Sketch Mark() {
  return [](juce::Graphics& g, juce::Rectangle<int> area) {
    const auto box = area.toFloat();
    const float side = box.getWidth();
    juce::Path halves;
    halves.addRectangle(box);
    const auto edge = [&](float along, float off) {
      return box.getRelativePoint(along, 0.6f + off - 0.24f * Bump(along, kPeak));
    };
    constexpr int kSteps = 32;
    halves.startNewSubPath(edge(0.0f, -0.06f));
    for (int i = 1; i <= kSteps; ++i) halves.lineTo(edge(static_cast<float>(i) / kSteps, -0.06f));
    for (int i = kSteps; i >= 0; --i) halves.lineTo(edge(static_cast<float>(i) / kSteps, 0.06f));
    halves.closeSubPath();
    halves.setUsingNonZeroWinding(false);
    const juce::Graphics::ScopedSaveState saved(g);
    g.reduceClipRegion(halves);
    g.fillRoundedRectangle(box.reduced(0.04f * side), 0.24f * side);
  };
}

audio::Poster AboutPoster() {
  return {"Four bands. No latency.",
          [](juce::Graphics& g, juce::Rectangle<float> window, const audio::Moment& now) {
            const float pressed = Pressed(now.poked);
            const float side = std::min(0.4f * window.getHeight(), 0.31f * window.getWidth());
            const float layer = 0.042f * side, gap = 0.03f * side * (1.0f - 0.85f * pressed);
            const float filling = 4.0f * layer + 5.0f * gap;
            const auto area =
                juce::Rectangle<float>(side, 0.66f * side + filling)
                    .withCentre({window.getX() + 0.805f * window.getWidth() - 6.0f * now.lean.x,
                                 window.getCentreY() - 4.0f * now.lean.y});

            juce::Path outline;
            outline.addRoundedRectangle(area, 0.2f * side);
            const juce::Graphics::ScopedSaveState saved(g);
            g.reduceClipRegion(outline);

            // The curve that all of it follows, which wanders a little.
            const auto wave = [&](float hz) {
              return std::sin(juce::MathConstants<float>::twoPi * hz * now.seconds);
            };
            const float peak = kPeak + 0.03f * wave(0.06f);
            const float high =
                0.17f * side * (1.0f - 0.35f * pressed) * (1.0f + 0.08f * wave(0.1f));
            const auto y = [&](float along) {
              return area.getCentreY() + 0.4f * high - high * Bump(along, peak);
            };
            // From `top` to `bottom` of that.
            const auto between = [&](float top, float bottom) {
              constexpr int kSteps = 120;
              juce::Path path;
              const auto point = [&](int i, float off) {
                const float along = static_cast<float>(i) / kSteps;
                return juce::Point<float>(area.getX() + along * side, y(along) + off);
              };
              path.startNewSubPath(point(0, top));
              for (int i = 1; i <= kSteps; ++i) path.lineTo(point(i, top));
              for (int i = kSteps; i >= 0; --i) path.lineTo(point(i, bottom));
              path.closeSubPath();
              return path;
            };

            const float half = filling / 2.0f;
            g.setColour(kInk);
            g.fillPath(between(-2.0f * side, -half));
            g.fillPath(between(half, 2.0f * side));
            for (size_t i = 0; i < kBandColours.size(); ++i) {
              const float top = -half + gap + static_cast<float>(i) * (layer + gap);
              g.setColour(kBandColours[i]);
              g.fillPath(between(top, top + layer));
            }
          }};
}

}  // namespace panini
