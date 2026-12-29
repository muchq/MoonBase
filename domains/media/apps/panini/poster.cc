#include "domains/media/apps/panini/poster.h"

#include <algorithm>
#include <cmath>

#include "domains/media/apps/panini/fillings.h"

namespace panini {
namespace {

// How far the press is closed: down at once, held, and slowly up again.
float Pressed(float poked) {
  const auto ease = [](float x) {
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
  };
  return ease(poked / 0.35f) * (1.0f - ease((poked - 1.0f) / 0.9f));
}

}  // namespace

audio::Poster AboutPoster() {
  return {"Press to taste.",
          [](juce::Graphics& g, juce::Rectangle<float> window, const audio::Moment& now) {
            const float width = window.getWidth(), height = window.getHeight();
            const float middle = window.getX() + 0.735f * width - 8.0f * now.lean.x;
            const float wide = 0.4f * width;
            const float breath = std::sin(juce::MathConstants<float>::twoPi * 0.12f * now.seconds);
            const float pressed = Pressed(now.poked);
            const float open = (1.0f - pressed) * (1.0f + 0.05f * breath) *
                               (0.6f + 0.4f * audio::Arrive(now.seconds, 0.8f));
            const float gap = 0.052f * height * open;

            const juce::Colour iron(0xff3a3633), crust(0xffa5682f), crumb(0xffe9d3a6);
            constexpr float kPlate = 0.045f, kBread = 0.1f, kThin = 0.022f, kThick = 0.042f;
            const float squash = 1.0f - 0.14f * pressed;
            const float total =
                (2.0f * kPlate + squash * (2.0f * kBread + 2.0f * kThin + 2.0f * kThick)) * height +
                7.0f * gap;
            float y = window.getCentreY() - total / 2.0f - 5.0f * now.lean.y;

            // The way it goes together.
            g.setColour(iron.withAlpha(0.3f));
            for (float side : {-0.36f, 0.36f})
              for (float at = y; at < y + total; at += 0.022f * height)
                g.fillRect(middle + side * wide - 1.0f, at, 2.0f,
                           std::min(0.011f * height, y + total - at));

            // `part` of the width, `from` its left.
            const auto slab = [&](juce::Colour colour, float from, float part, float high,
                                  float corner) {
              const juce::Rectangle<float> area(middle + (from - 0.5f) * wide, y, part * wide,
                                                high);
              juce::Path shape;
              shape.addRoundedRectangle(area, std::min(corner * height, high / 2.0f));
              g.setColour(colour);
              g.fillPath(shape);
              const juce::Graphics::ScopedSaveState saved(g);
              g.reduceClipRegion(shape);
              g.setColour(colour.darker(0.22f));
              g.fillRect(area.withTrimmedTop(0.7f * high));
            };
            const auto next = [&](float high) { y += high + gap; };
            const auto plate = [&](bool top) {
              const float high = kPlate * height;
              slab(iron, -0.04f, 1.08f, high, 0.012f);
              // Its ridges, towards the bread.
              g.setColour(iron);
              for (int i = 0; i < 9; ++i)
                g.fillRect(middle + (-0.42f + 0.105f * static_cast<float>(i) - 0.012f) * wide,
                           top ? y + high - 1.0f : y - 0.012f * height + 1.0f, 0.024f * wide,
                           0.012f * height);
              next(high);
            };
            const auto bread = [&](bool top) {
              const float high = kBread * squash * height;
              const juce::Rectangle<float> area(middle - 0.5f * wide, y, wide, high);
              juce::Path shape;
              shape.addRoundedRectangle(area.getX(), y, wide, high, 0.05f * height, 0.05f * height,
                                        top, top, !top, !top);
              g.setColour(crumb);
              g.fillPath(shape);
              const juce::Graphics::ScopedSaveState saved(g);
              g.reduceClipRegion(shape);
              g.setColour(crust);
              g.fillRect(top ? area.withHeight(0.42f * high) : area.withTrimmedTop(0.58f * high));
              g.setColour(iron.withAlpha(0.8f));
              for (int i = 0; i < 9; ++i)
                g.fillRect(area.getX() + (0.08f + 0.105f * static_cast<float>(i) - 0.018f) * wide,
                           top ? y : y + 0.8f * high, 0.036f * wide, 0.2f * high);
            };

            plate(true);
            bread(true);
            next(kBread * squash * height);
            const float thin = kThin * squash * height, thick = kThick * squash * height;
            for (float from : {0.02f, 0.35f, 0.68f})
              slab(kFillings[2].colour, from, 0.3f, thin, 1.0f);
            next(thin);
            for (float from : {0.04f, 0.52f}) slab(kFillings[1].colour, from, 0.44f, thick, 0.012f);
            next(thick);
            for (int i = 0; i < 6; ++i)
              slab(kFillings[3].colour, 0.07f + 0.15f * static_cast<float>(i), 0.11f, thin, 0.006f);
            next(thin);
            slab(kFillings[0].colour, 0.02f, 0.96f, thick, 0.016f);
            next(thick);
            bread(false);
            next(kBread * squash * height);
            plate(false);
          }};
}

}  // namespace panini
