#include "domains/media/apps/panini/poster.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>

#include "domains/media/apps/panini/food.h"

namespace panini {
namespace {

constexpr float kTwoPi = juce::MathConstants<float>::twoPi;
constexpr float kHop = 0.7f;  // Seconds that one is in the air.

}  // namespace

audio::Poster AboutPoster() {
  const auto halo = std::make_shared<audio::Halo>();
  return {
      "Press to taste.",
      [halo](juce::Graphics& g, juce::Rectangle<float> window, const audio::Moment& now) {
        const auto stage = audio::Stage(window);
        const float width = window.getWidth(), height = window.getHeight();
        const auto wave = [&](float hz, float phase) {
          return std::sin(kTwoPi * (hz * now.seconds + phase));
        };
        // A lamp over the counter, and tiles behind.
        g.setColour(juce::Colour(0x26fff8e4));
        const float tile = 0.115f * height;
        const auto far = now.lean * -4.0f;
        for (float y = window.getY() + 0.5f * tile; y < window.getBottom(); y += tile)
          g.fillRect(window.getX(), y + far.y, width, 2.5f);
        for (float x = window.getX() + 0.3f * tile; x < window.getRight(); x += tile)
          g.fillRect(x + far.x, window.getY(), 2.5f, height);
        halo->Draw(g, stage.getCentre().translated(0.0f, -0.08f * height), 0.6f * height,
                   juce::Colour(0xb0f8edc4), 0.92f + 0.08f * wave(0.2f, 0.0f));

        const float counter = window.getY() + 0.83f * height + 3.0f * now.lean.y;
        g.setGradientFill(juce::ColourGradient::vertical(
            juce::Colour(0xffc98a52), counter, juce::Colour(0xff9c6134), window.getBottom()));
        g.fillRect(window.getX(), counter, width, window.getBottom() - counter + 4.0f);
        g.setColour(juce::Colour(0x40f8e0b8));
        g.fillRect(window.getX(), counter, width, 0.008f * height);

        // It is pulled apart by a click, and springs back.
        const float pulled = now.poked < 10.0f ? audio::Ring(now.poked, 1.7f, 0.4f) *
                                                     std::min(1.0f, now.poked / 0.06f)
                                               : 0.0f;
        const float gap = 0.012f * width * (wave(0.17f, 0.0f) - 1.5f * pulled);
        const juce::Point<float> near = now.lean * -9.0f;
        const float thick = 0.115f * height, tall = 0.44f * height;
        const float top = counter - tall - 0.015f * height;
        const float left = window.getX() + 0.5f * width + near.x + gap;
        const float right = window.getX() + 0.925f * width + near.x - gap;
        const float line = top + 0.42f * tall + 0.5f * near.y;
        const auto cheese = [&](float x, float hang) {
          const float along = 2.0f * (x - left) / (right - left) - 1.0f;
          return line + hang * (1.0f - along * along);
        };
        float hang = 0.075f * height * (1.0f - 0.8f * pulled) + 0.004f * height * wave(0.3f, 0.2f);
        const auto leaves = [](size_t food) { return 0.07f * static_cast<float>(food); };
        for (size_t i = 0; i < kFoods.size(); ++i) {
          const float landed = now.poked - leaves(i) - kHop;
          if (landed > 0.0f) hang += 0.02f * height * audio::Ring(landed, 2.8f, 0.3f);
        }

        // Steam.
        for (int i = 0; i < 5; ++i) {
          const float rise = std::fmod(0.11f * now.seconds + 0.2f * static_cast<float>(i), 1.0f);
          const float x = left + (right - left) * (0.16f + 0.18f * static_cast<float>(i));
          juce::Path wisp;
          for (int step = 0; step <= 12; ++step) {
            const float up = static_cast<float>(step) / 12.0f;
            const juce::Point<float> at(
                x + 0.02f * width * std::sin(kTwoPi * (up + 0.5f * rise) + static_cast<float>(i)),
                line - 0.14f * height - (0.28f * rise + 0.14f * up) * height);
            step == 0 ? wisp.startNewSubPath(at) : wisp.lineTo(at);
          }
          g.setColour(juce::Colour(0xfff6f4ea).withAlpha(0.5f * rise * (1.0f - rise) * 2.0f));
          g.strokePath(wisp, juce::PathStrokeType(0.016f * height, juce::PathStrokeType::curved,
                                                  juce::PathStrokeType::rounded));
        }

        // Thinner strings sag below the one that they sit on.
        for (const auto [low, size] : {std::pair{0.15f, 0.011f}, {0.085f, 0.016f}, {0.0f, 0.03f}}) {
          juce::Path strand;
          const float from = left + 0.3f * thick, to = right + 0.3f * thick;
          const float drop = hang * (1.0f + 2.5f * low);
          strand.startNewSubPath(from, cheese(from, drop) + low * height);
          for (float x = from; x < to; x += 5.0f) strand.lineTo(x, cheese(x, drop) + low * height);
          DrawCheese(g, strand, size * height);
        }
        DrawBread(g, {left - 0.4f * thick, top, thick, tall}, true);
        DrawBread(g, {right, top, thick, tall}, false);

        constexpr std::array kPlaces{0.235f, 0.455f, 0.665f, 0.845f};
        for (size_t i = 0; i < kFoods.size(); ++i) {
          const auto phase = static_cast<float>(i);
          const float x = left + kPlaces[i] * (right - left) + 0.05f * thick;
          const float air = std::clamp((now.poked - leaves(i)) / kHop, 0.0f, 1.0f);
          const float up = 4.0f * air * (1.0f - air);
          // They sing by turns.
          const float song = std::max(0.0f, wave(0.31f, 0.27f * phase) - 0.45f) / 0.55f;
          const float settle = 0.9f + 0.1f * audio::Arrive(now.seconds - 0.1f * phase, 0.6f);
          DrawFood(
              g, i, {x, cheese(x, hang) - 0.01f * height - up * (0.17f + 0.03f * phase) * height},
              settle * 0.14f * height * (1.0f + 0.012f * wave(0.4f, 0.3f * phase)),
              {.wide = 1.0f - 0.12f * up,
               .sing = up > 0.0f ? 1.0f : song * std::abs(wave(2.2f, 0.1f * phase)),
               .turn = 0.04f * wave(0.27f, 0.4f * phase) + 0.25f * std::sin(kTwoPi * air),
               .look =
                   std::clamp(2.0f * now.lean.x + 0.6f * wave(0.09f, 0.3f * phase), -1.0f, 1.0f),
               .blink = std::fmod(now.seconds + 1.3f * phase, 4.1f) < 0.13f});
        }
      }};
}

}  // namespace panini
