#include "domains/media/apps/quokka/poster.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <tuple>

#include "domains/media/apps/quokka/scene.h"

namespace quokka {
namespace {

constexpr float kTwoPi = juce::MathConstants<float>::twoPi;
constexpr float kHop = 0.62f;  // Seconds.

void DrawCloud(juce::Graphics& g, juce::Point<float> at, float size) {
  for (const auto& [x, y, wide] :
       {std::tuple{-0.55f, 0.1f, 0.6f}, {0.0f, -0.12f, 0.85f}, {0.55f, 0.08f, 0.65f}})
    g.fillEllipse(juce::Rectangle(wide * size, 0.62f * wide * size)
                      .withCentre(at.translated(x * size, y * size)));
  g.fillRoundedRectangle(
      juce::Rectangle(1.6f * size, 0.3f * size).withCentre(at.translated(0.0f, 0.16f * size)),
      0.15f * size);
}

}  // namespace

audio::Poster AboutPoster() {
  const auto halo = std::make_shared<audio::Halo>();
  return {
      "It only wants to be louder.",
      [halo](juce::Graphics& g, juce::Rectangle<float> window, const audio::Moment& now) {
        const auto stage = audio::Stage(window);
        const float width = window.getWidth(), height = window.getHeight();
        const auto wave = [&](float hz, float phase) {
          return std::sin(kTwoPi * (hz * now.seconds + phase));
        };
        // A sun, with its rays going slowly round.
        const auto sun = window.getRelativePoint(0.88f, 0.14f) - now.lean * 5.0f;
        halo->Draw(g, sun, 0.42f * height, juce::Colour(0xb0fff3b0));
        for (int i = 0; i < 14; ++i) {
          const float turn = kTwoPi * static_cast<float>(i) / 14.0f + 0.12f * now.seconds;
          juce::Path ray;
          ray.addTriangle(
              sun.getPointOnCircumference(0.11f * height, turn - 0.08f),
              sun.getPointOnCircumference(0.11f * height, turn + 0.08f),
              sun.getPointOnCircumference(
                  height * (0.155f + 0.012f * wave(0.4f, 0.5f * static_cast<float>(i % 2))), turn));
          g.setColour(juce::Colour(0xffffd45c));
          g.fillPath(ray);
        }
        g.setColour(juce::Colour(0xffffdf7a));
        g.fillEllipse(juce::Rectangle(0.19f * height, 0.19f * height).withCentre(sun));

        g.setColour(juce::Colours::white.withAlpha(0.8f));
        for (const auto& [x, y, size, pace] : {std::tuple{0.2f, 0.12f, 0.11f, 0.006f},
                                               {0.62f, 0.2f, 0.09f, 0.01f},
                                               {0.95f, 0.3f, 0.08f, 0.008f}})
          DrawCloud(
              g,
              window.getRelativePoint(std::fmod(x + pace * now.seconds + 0.15f, 1.3f) - 0.15f, y) -
                  now.lean * (60.0f * size),
              size * height);

        // Waves coming up the sand, with foam along them.
        const float shore = window.getY() + 0.67f * height;
        const auto edge = [&](float reach) {
          juce::Path path;
          path.startNewSubPath(window.getX(), window.getBottom());
          for (float x = 0.0f; x <= width + 6.0f; x += 6.0f)
            path.lineTo(window.getX() + x, shore + reach +
                                               6.0f * std::sin(x / 83.0f + 0.5f * now.seconds) +
                                               3.0f * std::sin(x / 31.0f - 0.8f * now.seconds));
          path.lineTo(window.getRight(), window.getBottom());
          path.closeSubPath();
          return path;
        };
        const float tide = 9.0f * wave(0.16f, 0.0f);
        const auto wet = edge(tide - 10.0f), sand = edge(9.0f);
        g.setColour(juce::Colours::white.withAlpha(0.75f));
        g.strokePath(wet, juce::PathStrokeType(7.0f));
        g.setColour(juce::Colour(0xffe3c793));
        g.fillPath(wet);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xfffbeccb), 0.0f, shore,
                                               juce::Colour(0xffe9cd96), 0.0f, window.getBottom(),
                                               false));
        g.fillPath(sand);

        // It breathes, blinks, and hops with a squash at each end.
        const float t = std::min(now.poked, 10.0f);
        const float air = std::clamp((t - 0.1f) / kHop, 0.0f, 1.0f);
        const float up = 4.0f * air * (1.0f - air);
        float squash = 0.012f * wave(0.33f, 0.0f);
        if (t < 0.1f) squash -= 1.6f * t;
        if (t >= 0.1f && t < 0.1f + kHop) squash += 0.1f * std::cos(kTwoPi * air) * (1.0f - air);
        if (t >= 0.1f + kHop) squash -= 0.15f * audio::Ring(t - 0.1f - kHop, 3.0f, 0.18f);
        const float tall = 0.84f * std::min(stage.getHeight(), 1.3f * stage.getWidth()) *
                           (0.9f + 0.1f * audio::Arrive(now.seconds, 0.7f));
        const float ground = window.getY() + 0.93f * height;
        const float wide = 0.76f * tall * (1.0f - squash);
        const float high = tall * (1.0f + squash);
        const float middle = stage.getCentreX() - 3.0f * now.lean.x;
        const float shadow = 0.9f * wide * (1.0f - 0.45f * up);
        g.setColour(juce::Colour(0xff2b1d12).withAlpha(0.2f));
        g.fillEllipse(
            juce::Rectangle(shadow, 0.06f * tall).withCentre({middle, ground - 0.01f * tall}));
        const bool blink = std::fmod(now.seconds + 1.4f, 3.7f) < 0.13f;
        DrawQuokka(g,
                   juce::Rectangle(wide, high)
                       .withCentre({middle, ground - high / 2.0f - 0.24f * height * up}),
                   0.0f, blink || squash < -0.08f);
      }};
}

}  // namespace quokka
