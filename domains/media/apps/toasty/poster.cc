#include "domains/media/apps/toasty/poster.h"

#include <algorithm>
#include <cmath>
#include <memory>

#include "domains/media/apps/toasty/scene.h"

namespace toasty {
namespace {

constexpr float kTwoPi = juce::MathConstants<float>::twoPi;
constexpr float kDown = 0.12f, kFlight = 0.95f;  // Seconds.

}  // namespace

audio::Poster AboutPoster() {
  const auto halo = std::make_shared<audio::Halo>();
  return {
      "Set it and forget it.",
      [halo](juce::Graphics& g, juce::Rectangle<float> window, const audio::Moment& now) {
        const auto stage = audio::Stage(window);
        const float side = stage.getWidth();
        // The worktop.
        const float edge = window.getY() + 0.82f * window.getHeight();
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xfff0cfa0), 0.0f, edge,
                                               juce::Colour(0xffdfae78), 0.0f, window.getBottom(),
                                               false));
        g.fillRect(window.withTop(edge));
        g.setColour(juce::Colours::white.withAlpha(0.5f));
        g.fillRect(window.withTop(edge).withHeight(2.0f));

        // A click drops the lever. The toast flies, turns over once and lands back in the slot.
        const float t = now.poked;
        const float air = std::clamp((t - kDown) / kFlight, 0.0f, 1.0f);
        const float up = 4.0f * air * (1.0f - air);
        const float landed = t - kDown - kFlight;
        const float jolt = landed > 0.0f ? audio::Ring(landed, 3.0f, 0.2f) : 0.0f;
        const float press = t < kDown ? t / kDown : std::max(0.0f, 1.0f - (t - kDown) / 0.08f);

        const auto lean = now.lean * 6.0f;
        const float wide = 0.86f * side * (1.0f + 0.02f * jolt),
                    tall = 0.5f * side * (1.0f - 0.03f * jolt);
        const float ground = edge + 0.1f * side;
        const juce::Rectangle<float> body(stage.getCentreX() - wide / 2.0f - lean.x, ground - tall,
                                          wide, tall);
        g.setColour(juce::Colour(0xff2f1a10).withAlpha(0.22f));
        g.fillEllipse(juce::Rectangle(1.08f * wide, 0.1f * side)
                          .withCentre({body.getCentreX(), ground + 0.02f * side}));
        const float warm = 0.75f + 0.25f * std::sin(1.7f * now.seconds);
        halo->Draw(g, {body.getCentreX(), body.getY()}, 0.55f * side, juce::Colour(0xb0ff9a3c),
                   warm);

        // Steam, while it sits.
        for (int i = 0; i < 3; ++i) {
          const float rise = std::fmod(0.22f * now.seconds + static_cast<float>(i) / 3.0f, 1.0f);
          const float x = body.getCentreX() + (static_cast<float>(i) - 1.0f) * 0.17f * side;
          juce::Path wisp;
          for (int s = 0; s <= 16; ++s) {
            const float along = static_cast<float>(s) / 16.0f;
            const juce::Point<float> at(
                x + 0.022f * side *
                        std::sin(kTwoPi * (along + rise + 0.3f * static_cast<float>(i))),
                body.getY() - side * (0.36f + 0.12f * rise + 0.13f * along));
            s == 0 ? wisp.startNewSubPath(at) : wisp.lineTo(at);
          }
          g.setColour(
              juce::Colours::white.withAlpha(0.75f * std::sin(0.5f * kTwoPi * rise) * (1.0f - up)));
          g.strokePath(wisp, juce::PathStrokeType(0.014f * side, juce::PathStrokeType::curved,
                                                  juce::PathStrokeType::rounded));
        }

        const float size = 0.56f * side;
        const float rest = 0.012f * side * std::sin(1.3f * now.seconds) -
                           0.12f * side * (1.0f - audio::Arrive(now.seconds, 0.8f));
        const juce::Point<float> middle(
            body.getCentreX() - 0.4f * lean.x,
            body.getY() - 0.02f * side - rest + 0.1f * side * press - 0.3f * side * up);
        {
          const juce::Graphics::ScopedSaveState state(g);
          g.addTransform(juce::AffineTransform::rotation(kTwoPi * audio::Arrive(air, 1.0f))
                             .translated(middle));
          // Each click leaves it in for longer.
          DrawSlice(g, juce::Rectangle(size, 0.95f * size).withCentre({}),
                    0.35f + 0.16f * static_cast<float>(std::min(now.pokes, 4)));
        }
        g.setColour(juce::Colour(0xffa8672b));
        juce::Random random(now.pokes);
        for (int i = 0; i < 14 && air > 0.0f && air < 1.0f; ++i) {
          const float turn = 2.4f * (random.nextFloat() - 0.5f), pace = 0.5f + random.nextFloat();
          const float fly = air * pace;
          const float crumb = side * (0.006f + 0.01f * random.nextFloat());
          g.fillEllipse(juce::Rectangle(crumb, crumb)
                            .withCentre({body.getCentreX() + 0.45f * side * turn * fly,
                                         body.getY() - side * (1.4f * fly - 1.7f * fly * fly)}));
        }

        DrawBody(g, body, 0.13f * side);
        const float slot = body.getRight() - 0.13f * side;
        g.setColour(juce::Colour(0xff2a1610));
        g.fillRoundedRectangle(
            {slot - 0.011f * side, body.getY() + 0.13f * side, 0.022f * side, 0.25f * side},
            0.011f * side);
        DrawLever(g,
                  juce::Rectangle(0.14f * side, 0.065f * side)
                      .withCentre({slot, body.getY() + side * (0.15f + 0.2f * press)}),
                  juce::Colour(0xfffff6e6));
        // The plug-in's own curve, in chrome.
        juce::Path curve;
        const float left = body.getX() + 0.14f * side, middle_y = body.getY() + 0.26f * side;
        for (int i = 0; i <= 60; ++i) {
          const float x = static_cast<float>(i) / 30.0f - 1.0f;
          const juce::Point<float> at(left + 0.2f * side * (x + 1.0f),
                                      middle_y - 0.09f * side * std::tanh(3.0f * x));
          i == 0 ? curve.startNewSubPath(at) : curve.lineTo(at);
        }
        g.setColour(juce::Colour(0xfff3dcc0));
        g.strokePath(curve, juce::PathStrokeType(0.02f * side, juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));
      }};
}

}  // namespace toasty
