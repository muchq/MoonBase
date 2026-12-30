#include "domains/media/apps/magpie/bird.h"

#include <cmath>

namespace magpie {
namespace {

const juce::Colour kWhite{0xfff4f1ff}, kSheen{0xff3f8fe0};

// From the shoulder down the back, with the tail that is half of it.
juce::Path Body() {
  juce::Path path;
  path.startNewSubPath(0.42f, -0.78f);  // The beak.
  path.lineTo(0.27f, -0.85f);
  path.quadraticTo(0.2f, -0.98f, 0.06f, -0.93f);     // The head.
  path.quadraticTo(-0.02f, -0.88f, -0.04f, -0.76f);  // The nape.
  path.quadraticTo(-0.12f, -0.55f, -0.24f, -0.42f);  // The back.
  path.lineTo(-0.62f, -0.1f);                        // The tail.
  path.lineTo(-0.55f, -0.02f);
  path.lineTo(-0.12f, -0.24f);
  path.quadraticTo(0.14f, -0.16f, 0.24f, -0.42f);  // The belly.
  path.quadraticTo(0.3f, -0.6f, 0.27f, -0.72f);    // The breast.
  path.closeSubPath();
  return path;
}

juce::Path Legs() {
  juce::Path legs;
  for (float x : {-0.03f, 0.08f}) {
    legs.addLineSegment({x, -0.24f, x + 0.01f, -0.02f}, 0.035f);
    legs.addLineSegment({x - 0.03f, -0.015f, x + 0.09f, -0.015f}, 0.03f);
  }
  return legs;
}

juce::Path Belly() {
  juce::Path belly;
  belly.startNewSubPath(0.25f, -0.56f);
  belly.quadraticTo(0.25f, -0.2f, -0.06f, -0.25f);
  belly.quadraticTo(0.1f, -0.36f, 0.12f, -0.55f);
  belly.closeSubPath();
  return belly;
}

juce::Path Shoulder() {
  juce::Path shoulder;
  shoulder.startNewSubPath(0.06f, -0.68f);
  shoulder.quadraticTo(0.1f, -0.5f, -0.1f, -0.42f);
  shoulder.quadraticTo(-0.06f, -0.6f, 0.06f, -0.68f);
  shoulder.closeSubPath();
  return shoulder;
}

juce::Path Sheen() {
  juce::Path sheen;
  sheen.startNewSubPath(-0.16f, -0.38f);
  sheen.lineTo(-0.5f, -0.1f);
  sheen.lineTo(-0.47f, -0.075f);
  sheen.lineTo(-0.1f, -0.33f);
  sheen.closeSubPath();
  return sheen;
}

}  // namespace

juce::Path BirdPath() {
  juce::Path bird = Body();
  bird.addPath(Legs());
  return bird;
}

void DrawBird(juce::Graphics& g, juce::Point<float> feet, float height, juce::Colour dark) {
  const auto place = juce::AffineTransform::scale(height).translated(feet);
  // A light round it, to stand out from a dark sky.
  g.setColour(kWhite.withAlpha(0.85f));
  g.strokePath(BirdPath(), juce::PathStrokeType(0.07f, juce::PathStrokeType::curved), place);
  g.setColour(dark);
  g.fillPath(Legs(), place);
  g.fillPath(Body(), place);
  g.setColour(kWhite);
  g.fillPath(Belly(), place);
  g.fillPath(Shoulder(), place);
  g.setColour(kSheen);
  g.fillPath(Sheen(), place);
  g.setColour(kWhite);
  g.fillEllipse(juce::Rectangle<float>(0.05f * height, 0.05f * height)
                    .withCentre(juce::Point<float>(0.17f, -0.84f).transformedBy(place)));
}

audio::Poster AboutPoster(juce::Colour wave, juce::Colour dark) {
  return {"Finders, keepers.",
          [=](juce::Graphics& g, juce::Rectangle<float> window, const audio::Moment& now) {
            const auto stage = audio::Stage(window).translated(-4.0f * now.lean.x, 0.0f);
            // Behind the words.
            g.setGradientFill({dark.withAlpha(0.75f), window.getRelativePoint(0.45f, 0.0f),
                               dark.withAlpha(0.0f), window.getRelativePoint(0.65f, 0.0f), false});
            g.fillRect(window);
            audio::DrawStars(g, window.withLeft(stage.getX()), now, kWhite.withAlpha(0.7f));
            constexpr int kBars = 31;
            const float apart = stage.getWidth() / kBars;
            const float ground = stage.getRelativePoint(0.0f, 0.8f).y;
            const auto high = [&](int bar) {
              const float away = static_cast<float>(bar - kBars / 2) / (kBars / 2);
              const float swell = std::sin(1.1f * static_cast<float>(bar) + 2.0f * now.seconds);
              return (0.12f + 0.05f * swell) * (1.0f - away * away) * stage.getHeight() + 2.0f;
            };
            g.setColour(wave);
            for (int bar = 0; bar < kBars; ++bar)
              g.fillRect(juce::Rectangle<float>(0.5f * apart, 2.0f * high(bar))
                             .withCentre({stage.getX() + (static_cast<float>(bar) + 0.5f) * apart,
                                          ground}));
            // Two hops, the second lower.
            const float t = now.poked;
            const float hop = t < 0.5f   ? t * (0.5f - t) * 4.0f
                              : t < 0.8f ? (t - 0.5f) * (0.8f - t) * 4.0f
                                         : 0.0f;
            DrawBird(g,
                     {stage.getCentreX() + 0.08f * stage.getWidth(),
                      ground - high(kBars / 2) - hop * stage.getHeight()},
                     0.55f * stage.getHeight(), dark);
          }};
}

}  // namespace magpie
