#include "domains/media/apps/galah/poster.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>

#include "domains/media/apps/galah/bird.h"

namespace galah {
namespace {

constexpr float kTwoPi = juce::MathConstants<float>::twoPi;
constexpr float kUp = 1.1f;  // Seconds that a bird is in the air.

}  // namespace

audio::Poster AboutPoster() {
  const auto halo = std::make_shared<audio::Halo>();
  return {
      "Four birds, one wire.",
      [halo](juce::Graphics& g, juce::Rectangle<float> window, const audio::Moment& now) {
        const auto stage = audio::Stage(window);
        const float width = window.getWidth(), height = window.getHeight();
        const auto wave = [&](float hz, float phase) {
          return std::sin(kTwoPi * (hz * now.seconds + phase));
        };
        // The sun, about to go.
        const float land = window.getY() + 0.84f * height;
        const juce::Point<float> sun(stage.getCentreX() - 6.0f * now.lean.x, land - 0.16f * height);
        halo->Draw(g, sun, 0.62f * height, juce::Colour(0xc8f8e6a0),
                   0.92f + 0.08f * wave(0.2f, 0.0f));
        g.setColour(juce::Colour(0xfff4e2a6));
        g.fillEllipse(juce::Rectangle(0.44f * height, 0.44f * height).withCentre(sun));

        // Far hills, near scrub and the red earth, each moving more than the last.
        const auto ridge = [&](float up, float rough, float step, float shift) {
          juce::Path path;
          path.startNewSubPath(window.getX(), window.getBottom());
          for (float x = 0.0f; x <= width + 6.0f; x += 6.0f) {
            const float at = (x + shift) / step;
            path.lineTo(window.getX() + x,
                        land - up - rough * (std::sin(at) + 0.5f * std::sin(2.7f * at + 1.0f)));
          }
          path.lineTo(window.getRight(), window.getBottom());
          path.closeSubPath();
          return path;
        };
        g.setColour(juce::Colour(0x66b0709a));
        g.fillPath(ridge(0.07f * height, 0.022f * height, 0.13f * width, 8.0f * now.lean.x));
        g.setColour(juce::Colour(0xffd98457));
        g.fillPath(ridge(0.0f, 0.006f * height, 0.21f * width, 16.0f * now.lean.x));

        // The wire hangs between two poles, and bounces when they leave it and come back.
        const float tall = 0.21f * std::min(height, 1.1f * stage.getWidth());
        const float line = stage.getCentreY() + 0.02f * height - 6.0f * now.lean.y;
        const auto leaves = [&](size_t bird) { return 0.09f * static_cast<float>(bird); };
        float bounce = 0.006f * height * wave(0.23f, 0.3f);
        for (size_t i = 0; i < kBirds.size(); ++i) {
          const float gone = now.poked - leaves(i);
          if (gone > 0.0f) bounce -= 0.018f * height * audio::Ring(gone, 2.6f, 0.35f);
          if (gone > kUp) bounce += 0.022f * height * audio::Ring(gone - kUp, 2.6f, 0.35f);
        }
        const float from = window.getX() + 0.505f * width - 10.0f * now.lean.x;
        const float to = window.getRight() + 0.05f * width - 10.0f * now.lean.x;
        const auto wire = [&](float x) {
          const float along = 2.0f * (x - from) / (to - from) - 1.0f;
          return line + (0.07f * height + bounce) * (1.0f - along * along);
        };
        const juce::Colour ink(0xff2a1626);
        g.setColour(juce::Colour(0xff6a4238));
        const float thick = 0.018f * height;
        g.fillRect(from - thick / 2.0f, line - 0.07f * height, thick, window.getBottom() - line);
        g.fillRect(from - 2.0f * thick, line - 0.02f * height, 4.0f * thick, 0.6f * thick);
        juce::Path cable;
        cable.startNewSubPath(from, wire(from));
        for (float x = from; x <= window.getRight() + 4.0f; x += 4.0f) cable.lineTo(x, wire(x));
        g.setColour(ink);
        g.strokePath(cable, juce::PathStrokeType(0.0065f * height));

        constexpr std::array kPlaces{0.18f, 0.43f, 0.67f, 0.88f};
        for (size_t i = 0; i < kBirds.size(); ++i) {
          const auto phase = static_cast<float>(i);
          const float x = stage.getX() + kPlaces[i] * stage.getWidth() - 10.0f * now.lean.x;
          const float air = std::clamp((now.poked - leaves(i)) / kUp, 0.0f, 1.0f);
          const float up = std::sin(juce::MathConstants<float>::pi * air);
          const bool flying = air > 0.0f && air < 1.0f;
          const float beat =
              flying ? 0.5f + 0.5f * std::sin(kTwoPi * (6.5f * now.poked + 0.2f * phase)) : 0.0f;
          // They sing by turns, and now and then one looks the other way.
          const float song = std::max(0.0f, wave(0.31f, 0.27f * phase) - 0.45f) / 0.55f;
          const float settle = 0.9f + 0.1f * audio::Arrive(now.seconds - 0.1f * phase, 0.6f);
          DrawBird(g, kBirds[i],
                   {x + 0.03f * width * std::sin(kTwoPi * air),
                    wire(x) - up * (0.2f + 0.04f * phase) * height},
                   settle * tall * (1.0f + 0.012f * wave(0.4f, 0.3f * phase)),
                   {.wide = 1.12f,
                    .sing = flying ? 0.8f : song * std::abs(wave(2.2f, 0.1f * phase)),
                    .flap = std::min(1.0f, 4.0f * up) * beat,
                    .turn = 0.03f * wave(0.27f, 0.4f * phase) + 0.12f * std::sin(kTwoPi * air),
                    .left = std::fmod(now.seconds + 3.1f * phase, 11.0f) > 7.5f});
        }
      }};
}

}  // namespace galah
