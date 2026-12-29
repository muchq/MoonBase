#include "domains/media/apps/squish/poster.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <memory>

#include "domains/media/apps/squish/scene.h"

namespace squish {
namespace {

constexpr float kTwoPi = juce::MathConstants<float>::twoPi;

// Falling slowly, and nearer ones faster and moving more with the mouse.
void DrawSprinkles(juce::Graphics& g, juce::Rectangle<float> window, const audio::Moment& now) {
  const juce::Colour colours[] = {juce::Colour(0xff35a596), kJam, kCustard, kIcing,
                                  juce::Colour(0xff8468c8)};
  juce::Random random(5);
  for (int i = 0; i < 70; ++i) {
    const float near = random.nextFloat(), across = random.nextFloat();
    const float down =
        std::fmod(random.nextFloat() + (0.02f + 0.04f * near) * now.seconds, 1.0f) * 1.1f - 0.05f;
    const float turn = kTwoPi * random.nextFloat() + (0.3f + near) * now.seconds;
    const auto at = window.getRelativePoint(across, down) - now.lean * (4.0f + 14.0f * near);
    const float size = 3.0f + 4.0f * near;
    const auto end = juce::Point(size, 0.0f).rotatedAboutOrigin(turn);
    juce::Path sprinkle;
    sprinkle.startNewSubPath(at - end);
    sprinkle.lineTo(at + end);
    g.setColour(colours[static_cast<size_t>(random.nextInt(std::size(colours)))]);
    g.strokePath(sprinkle,
                 {0.8f * size, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded});
  }
}

// Flags on a string that sags between its nails.
void DrawBunting(juce::Graphics& g, juce::Rectangle<float> window, const audio::Moment& now) {
  constexpr int kFlags = 14;
  const float width = window.getWidth(), size = 0.1f * window.getHeight();
  const auto at = [&](float along) {
    const float sag = std::abs(std::sin(kTwoPi * along));
    return juce::Point(window.getX() + along * width - 6.0f * now.lean.x,
                       window.getY() + size * (0.1f + 0.7f * sag));
  };
  juce::Path string;
  string.startNewSubPath(at(-0.02f));
  for (float along = 0.0f; along <= 1.03f; along += 0.01f) string.lineTo(at(along));
  const juce::Colour colours[] = {kIcing, kCream, juce::Colour(0xff7fd0bb), kCustard};
  for (int i = 0; i < kFlags; ++i) {
    const float along = (static_cast<float>(i) + 0.5f) / kFlags;
    const float sway = 0.12f * std::sin(1.3f * now.seconds + 0.9f * static_cast<float>(i));
    const auto left = at(along - 0.026f), right = at(along + 0.026f);
    juce::Path flag;
    flag.startNewSubPath(left);
    flag.lineTo(right);
    flag.lineTo((left + right) / 2.0f + juce::Point(sway * size, size));
    flag.closeSubPath();
    g.setColour(colours[i % 4]);
    g.fillPath(flag);
  }
  g.setColour(kPlum.withAlpha(0.6f));
  g.strokePath(string, juce::PathStrokeType(1.5f));
}

// `top` is the middle of its plate.
void DrawStand(juce::Graphics& g, juce::Point<float> top, float width) {
  const juce::Colour pale(0xfff7f5f1), shade(0xffcfe6de);
  const auto disc = [&](float down, float wide, float tall) {
    return juce::Rectangle(wide * width, tall * width)
        .withCentre(top.translated(0.0f, down * width));
  };
  juce::Path stem;
  const auto edge = [&](float x, float y) { return top.translated(x * width, y * width); };
  stem.startNewSubPath(edge(-0.09f, 0.03f));
  stem.quadraticTo(edge(-0.03f, 0.13f), edge(-0.05f, 0.18f));
  stem.quadraticTo(edge(-0.06f, 0.24f), edge(-0.2f, 0.27f));
  stem.lineTo(edge(0.2f, 0.27f));
  stem.quadraticTo(edge(0.06f, 0.24f), edge(0.05f, 0.18f));
  stem.quadraticTo(edge(0.03f, 0.13f), edge(0.09f, 0.03f));
  stem.closeSubPath();
  g.setGradientFill(
      juce::ColourGradient::horizontal(pale, top.x - 0.05f * width, shade, top.x + 0.2f * width));
  g.fillPath(stem);
  g.setColour(shade.darker(0.12f));
  g.fillEllipse(disc(0.035f, 1.0f, 0.13f));
  g.setColour(pale);
  g.fillEllipse(disc(0.0f, 1.0f, 0.13f));
  // Lace round the rim.
  g.setColour(kIcing);
  for (int i = 0; i < 40; ++i) {
    const float turn = kTwoPi * static_cast<float>(i) / 40.0f;
    g.fillEllipse(juce::Rectangle(0.018f * width, 0.012f * width)
                      .withCentre(top.translated(0.47f * width * std::cos(turn),
                                                 0.052f * width * std::sin(turn))));
  }
  g.setColour(kPlum.withAlpha(0.14f));  // The jelly's shadow.
  g.fillEllipse(disc(0.008f, 0.78f, 0.08f));
}

}  // namespace

audio::Poster AboutPoster() {
  const auto halo = std::make_shared<audio::Halo>();
  return {
      "Go on, give it a squeeze.",
      [halo](juce::Graphics& g, juce::Rectangle<float> window, const audio::Moment& now) {
        const auto stage = audio::Stage(window);
        const float height = window.getHeight();
        DrawGingham(g, window, height / 14.0f);
        halo->Draw(g, stage.getCentre() - now.lean * 4.0f, 0.62f * height,
                   juce::Colour(0xb0fffbe8));
        DrawBunting(g, window, now);
        DrawSprinkles(g, window, now);

        const float shelf = window.getY() + 0.86f * height;
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xfffae9d2), 0.0f, shelf,
                                               juce::Colour(0xffe3c39d), 0.0f, window.getBottom(),
                                               false));
        g.fillRect(window.withTop(shelf));
        g.setColour(juce::Colours::white.withAlpha(0.8f));
        g.fillRect(window.withTop(shelf).withHeight(3.0f));

        // It is pressed flat, springs back, and takes its time to settle.
        const float t = std::min(now.poked, 10.0f);
        const float press = t < 0.08f ? t / 0.08f : audio::Ring(t - 0.08f, 2.6f, 0.4f);
        const float squash = 0.3f * press + 0.012f * std::sin(kTwoPi * 0.4f * now.seconds);
        const float wobble = 0.025f * std::sin(kTwoPi * 0.31f * now.seconds) +
                             0.1f * std::sin(kTwoPi * 2.1f * t) * std::exp(-t / 0.7f) -
                             0.03f * now.lean.x;
        const float size = 0.62f * std::min(stage.getHeight(), 1.2f * stage.getWidth()) *
                           (0.9f + 0.1f * audio::Arrive(now.seconds, 0.7f));
        const float wide = size * (1.12f + 0.8f * squash), tall = size * (1.0f - squash);
        const juce::Point<float> plate(stage.getCentreX() - 3.0f * now.lean.x,
                                       shelf - 0.18f * height);
        g.setColour(kPlum.withAlpha(0.16f));  // The stand's shadow.
        g.fillEllipse(juce::Rectangle(0.75f * size, 0.07f * size)
                          .withCentre({plate.x, plate.y + 0.42f * size}));
        DrawStand(g, plate, 1.55f * size);
        const bool blink = std::fmod(now.seconds + 1.1f, 3.9f) < 0.13f;
        DrawJelly(
            g, juce::Rectangle(wide, tall).withCentre({plate.x, plate.y - tall / 2.0f + 4.0f}),
            {.squash = std::clamp(3.0f * squash, 0.0f, 1.0f), .wobble = wobble, .blink = blink});
      }};
}

}  // namespace squish
