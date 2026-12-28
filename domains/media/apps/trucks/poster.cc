#include "domains/media/apps/trucks/poster.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

namespace trucks {
namespace {

constexpr float kTwoPi = juce::MathConstants<float>::twoPi;
constexpr float kHorizon = 0.66f;
constexpr float kAir = 0.95f;  // Seconds an ollie takes.
const juce::Colour kPink{0xffff5fa8};
const juce::Colour kGold{0xffffc53a};
const juce::Colour kTeal{0xff2fd6c3};
const juce::Colour kNight{0xff150b32};

// The ground, up from the floor, at a place along the ride: 0..1 or so.
float Ground(float along) {
  const auto hump = [&](float every, float at, float wide) {
    const float from = along - every * std::round((along - at) / every) - at;
    return std::exp(-from * from / (wide * wide));
  };
  return hump(15.0f, 4.0f, 1.9f) + 0.55f * hump(15.0f, 10.5f, 1.3f);
}

// A deck and two wheels, on a floor at 0, 100 across.
void DrawBoard(juce::Graphics& g, float spun) {
  juce::Path deck;
  deck.startNewSubPath(-52.0f, -33.0f);
  deck.quadraticTo(-43.0f, -22.0f, -30.0f, -22.0f);
  deck.lineTo(30.0f, -22.0f);
  deck.quadraticTo(43.0f, -22.0f, 52.0f, -33.0f);
  const juce::PathStrokeType thick(7.0f, juce::PathStrokeType::curved,
                                   juce::PathStrokeType::rounded);
  g.setColour(juce::Colour(0xff8a2f5c));
  g.strokePath(deck, thick, juce::AffineTransform::translation(0.0f, 2.6f));
  g.setGradientFill({kGold, -50.0f, 0.0f, kPink, 50.0f, 0.0f, false});
  g.strokePath(deck, juce::PathStrokeType(5.0f, juce::PathStrokeType::curved,
                                          juce::PathStrokeType::rounded));
  for (const float x : {-26.0f, 26.0f}) {
    g.setColour(juce::Colour(0xffd6d3ea));
    g.drawLine(x, -19.0f, x, -9.0f, 5.0f);
    const auto wheel = juce::Rectangle(17.0f, 17.0f).withCentre({x, -8.5f});
    g.setColour(kTeal);
    g.fillEllipse(wheel);
    g.setColour(juce::Colour(0xfffff3e0));
    g.drawEllipse(wheel.reduced(1.0f), 2.0f);
    for (int spoke = 0; spoke < 3; ++spoke) {
      const float turn = spun + kTwoPi * static_cast<float>(spoke) / 3.0f;
      g.drawLine({wheel.getCentre(), wheel.getCentre().getPointOnCircumference(6.0f, turn)}, 1.6f);
    }
  }
}

}  // namespace

audio::Poster AboutPoster() {
  const auto halo = std::make_shared<audio::Halo>();
  return {
      "Drums that land it. Mostly.",
      [halo](juce::Graphics& g, juce::Rectangle<float> window, const audio::Moment& now) {
        const auto stage = audio::Stage(window);
        const float width = window.getWidth(), height = window.getHeight();
        const float horizon = window.getY() + kHorizon * height;
        const float middle = stage.getCentreX() - 6.0f * now.lean.x;
        {
          juce::ColourGradient dusk(kNight, 0.0f, window.getY(), juce::Colour(0xfff0785c), 0.0f,
                                    horizon, false);
          dusk.addColour(0.45, juce::Colour(0xff3d1a68));
          dusk.addColour(0.78, juce::Colour(0xff9a2f78));
          g.setGradientFill(dusk);
          g.fillRect(window.withBottom(horizon));
        }
        audio::DrawStars(g, window.withBottom(window.getY() + 0.42f * height), now,
                         juce::Colours::white);

        // The sun, going down behind blinds.
        const float radius = 0.4f * stage.getWidth();
        const juce::Point<float> sun(
            middle, horizon - radius * (0.1f + 0.42f * audio::Arrive(now.seconds, 1.6f)));
        halo->Draw(g, sun, 1.7f * radius, kPink.withAlpha(0.5f));
        juce::Path slats;
        const auto slat = [&](float from, float to) {
          from = std::max(from, sun.y - radius);
          to = std::min({to, sun.y + radius, horizon});
          if (from >= to) return;
          const float high = std::asin((from - sun.y) / radius);
          const float low = std::asin((to - sun.y) / radius);
          constexpr int kSteps = 48;
          for (int i = 0; i <= 2 * kSteps + 1; ++i) {  // Down the right, and up the left.
            const bool right = i <= kSteps;
            const int step = right ? i : 2 * kSteps + 1 - i;
            const float turn = high + (low - high) * static_cast<float>(step) / kSteps;
            const juce::Point<float> at(sun.x + (right ? radius : -radius) * std::cos(turn),
                                        sun.y + radius * std::sin(turn));
            i == 0 ? slats.startNewSubPath(at) : slats.lineTo(at);
          }
          slats.closeSubPath();
        };
        float from = sun.y - radius;
        for (int i = 0; i < 9; ++i) {
          const float down = (static_cast<float>(i) + std::fmod(0.35f * now.seconds, 1.0f)) / 9.0f;
          const float gap = sun.y + 1.1f * radius * down;
          slat(from, gap);
          from = gap + 1.0f + 13.0f * down;
        }
        slat(from, horizon);
        g.setGradientFill(
            {juce::Colour(0xfffff0a0), 0.0f, sun.y - radius, kPink, 0.0f, sun.y + radius, false});
        g.fillPath(slats);

        // The floor of the park, coming towards us.
        const auto floor = window.withTop(horizon);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff5a1c66), 0.0f, horizon, kNight,
                                               0.0f, floor.getBottom(), false));
        g.fillRect(floor);
        for (int i = 0; i < 12; ++i) {
          const float away = 12.0f - (static_cast<float>(i) + std::fmod(0.9f * now.seconds, 1.0f));
          const float y = horizon + floor.getHeight() * 0.62f / (0.55f * away + 0.08f);
          if (y > floor.getBottom()) continue;
          g.setColour(kPink.withAlpha(std::min(0.8f, 1.6f / away)));
          g.fillRect(window.getX(), y, width, 1.4f);
        }
        for (int i = -16; i <= 16; ++i) {
          g.setColour(kPink.withAlpha(0.42f));
          const auto n = static_cast<float>(i);
          g.drawLine(middle + 22.0f * n, horizon, middle + 130.0f * n, floor.getBottom(), 1.2f);
        }

        // A ramp, and the board.
        constexpr float kSpeed = 1.9f;
        const float ride = kSpeed * now.seconds, step = 0.17f * stage.getWidth();
        const float base = horizon + 0.2f * floor.getHeight() + 0.1f * height;
        const float tall = 0.3f * stage.getHeight();
        const auto top = [&](float x) { return base - tall * Ground(ride + (x - middle) / step); };
        juce::Path ramp;
        ramp.startNewSubPath(window.getX(), base + 6.0f);
        for (float x = window.getX(); x <= window.getRight() + 3.0f; x += 3.0f)
          ramp.lineTo(x, top(x));
        ramp.lineTo(window.getRight() + 3.0f, base + 6.0f);
        ramp.closeSubPath();
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xf0431a63), 0.0f, base - tall,
                                               juce::Colour(0xff1d0e40), 0.0f, base, false));
        g.fillPath(ramp);
        g.setColour(kTeal.withAlpha(0.25f));
        g.strokePath(ramp, juce::PathStrokeType(7.0f));
        g.setColour(kTeal);
        g.strokePath(ramp, juce::PathStrokeType(2.4f));

        const float size = 0.0036f * stage.getWidth();
        const float half = 26.0f * size;
        const float back = top(middle - half), front = top(middle + half);
        const float air = std::clamp(now.poked / kAir, 0.0f, 1.0f);
        const float up = 4.0f * air * (1.0f - air);
        // Once round, a different way each time.
        const float flip =
            (now.pokes % 2 == 0 ? -1.0f : 1.0f) * kTwoPi * (air * air * (3.0f - 2.0f * air));
        const float lift = 0.3f * stage.getHeight() * up;
        g.addTransform(juce::AffineTransform::translation(0.0f, 20.0f)
                           .scaled(size)
                           .rotated((1.0f - up) * std::atan2(front - back, 2.0f * half) + flip)
                           .translated(middle, (back + front) / 2.0f - lift - 20.0f * size));
        DrawBoard(g, 9.0f * now.seconds);
      }};
}

}  // namespace trucks
