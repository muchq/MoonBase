#include "domains/media/apps/squish/poster.h"

#include <algorithm>
#include <cmath>
#include <memory>

namespace squish {

audio::Poster AboutPoster(const audio::Space& space) {
  const auto moon = std::make_shared<juce::Image>();
  const auto halo = std::make_shared<audio::Halo>();
  return {"Go on, give it a squeeze.",
          [&space, moon, halo](juce::Graphics& g, juce::Rectangle<float> window,
                               const audio::Moment& now) {
            constexpr float kTwoPi = juce::MathConstants<float>::twoPi;
            const auto stage = audio::Stage(window);
            if (moon->isNull())
              *moon = audio::MoonPicture(juce::roundToInt(0.6f * stage.getWidth()),
                                         juce::Colour(0xfffffaf0), juce::Colour(0xff54488f), 0.55f);
            const auto& theme = space.nebula.theme();
            audio::DrawStars(g, window, now, juce::Colours::white);
            const float radius =
                0.28f * stage.getWidth() * (0.86f + 0.14f * audio::Arrive(now.seconds, 1.4f));
            const auto middle =
                stage.getCentre().translated(0.0f, 5.0f * std::sin(0.7f * now.seconds)) -
                now.lean * 12.0f;
            halo->Draw(g, middle, 0.6f * stage.getWidth(), juce::Colours::white.withAlpha(0.75f));

            // The ring is never still. A click pulls it tight, and the moon springs back.
            const float t = now.poked;
            const float press = t < 0.1f ? t / 0.1f : audio::Ring(t - 0.1f, 1.9f, 0.5f);
            const float squeeze = 0.05f + 0.05f * std::sin(1.1f * now.seconds) + 0.9f * press;
            const float wide = radius * (1.0f - 0.26f * squeeze);
            const float tall = radius * (1.0f + 0.16f * squeeze);
            const float out =
                juce::jmap(std::clamp(squeeze, 0.0f, 1.0f), 1.55f * radius, 0.8f * radius);

            const juce::Graphics::ScopedSaveState state(g);
            g.addTransform(juce::AffineTransform::rotation(-0.3f).translated(middle));
            const auto draw = [&](bool near) {
              juce::Path ring;
              constexpr int kSteps = 90;
              for (int i = 0; i <= kSteps; ++i) {
                const float turn = (static_cast<float>(i) / kSteps + (near ? 0.0f : 1.0f)) / 2.0f;
                const juce::Point<float> at(out * std::cos(kTwoPi * turn),
                                            0.27f * out * std::sin(kTwoPi * turn));
                i == 0 ? ring.startNewSubPath(at) : ring.lineTo(at);
              }
              g.setColour(theme.blue.withAlpha(0.16f));
              g.strokePath(ring, juce::PathStrokeType(18.0f));
              g.setColour(theme.blue);
              g.strokePath(ring, juce::PathStrokeType(9.0f));
              g.setColour(juce::Colours::white.withAlpha(0.45f));
              g.strokePath(ring, juce::PathStrokeType(2.0f),
                           juce::AffineTransform::translation(0, -2));
            };
            draw(false);
            g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
            g.setOpacity(1.0f);
            g.drawImage(*moon, juce::Rectangle(2.0f * wide, 2.0f * tall).withCentre({0.0f, 0.0f}));
            draw(true);
          }};
}

}  // namespace squish
