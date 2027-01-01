#include "domains/media/libs/audio/ui/poster.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "domains/media/libs/audio/ui/surface.h"
#include "domains/media/libs/audio/ui/texture.h"

namespace audio {
namespace {

constexpr float kTwoPi = juce::MathConstants<float>::twoPi;

}  // namespace

Poster MarkPoster(std::function<void(juce::Graphics&, juce::Rectangle<int>)> mark,
                  juce::Colour colour, juce::String line) {
  return {std::move(line),
          [=, mark = std::move(mark)](juce::Graphics& g, juce::Rectangle<float> window,
                                      const Moment& now) {
            const auto stage = Stage(window);
            const auto middle =
                stage.getCentre().translated(0.0f, 6.0f * std::sin(now.seconds)) - now.lean * 12.0f;
            const float size = 0.72f * stage.getWidth() * (0.9f + 0.1f * Arrive(now.seconds, 1.0f));
            DrawHalo(g, middle, 0.9f * size, colour.withAlpha(0.2f));
            g.addTransform(juce::AffineTransform::rotation(0.3f * std::exp(-now.poked) *
                                                           std::sin(9.0f * now.poked))
                               .translated(middle));
            g.setColour(colour);
            mark(g, juce::Rectangle(size, size).withCentre({}).toNearestInt());
          }};
}

juce::Rectangle<float> Stage(juce::Rectangle<float> window) {
  const auto right = window.withTrimmedLeft(0.47f * window.getWidth());
  const float side = std::min(0.92f * right.getWidth(), 0.8f * right.getHeight());
  return right.withSizeKeepingCentre(side, side);
}

float Arrive(float seconds, float length) {
  const float left = 1.0f - std::clamp(seconds / length, 0.0f, 1.0f);
  return 1.0f - left * left * left;
}

float Ring(float seconds, float hz, float decay_s) {
  return std::cos(kTwoPi * hz * seconds) * std::exp(-seconds / decay_s);
}

void DrawStars(juce::Graphics& g, juce::Rectangle<float> area, const Moment& moment,
               juce::Colour colour) {
  constexpr int kStars = 110;
  juce::Random random(7);  // The same sky every time.
  for (int i = 0; i < kStars; ++i) {
    const float near = random.nextFloat();
    const float x = random.nextFloat(), y = random.nextFloat();
    const float pace = 0.15f + 0.5f * random.nextFloat(), phase = random.nextFloat();
    const float bright = 0.55f + 0.45f * std::sin(kTwoPi * (pace * moment.seconds + phase));
    const float size = 0.8f + 1.9f * near * near * near;
    const auto at = area.getRelativePoint(x, y) - moment.lean * (2.0f + 14.0f * near * near);
    g.setColour(colour.withMultipliedAlpha(bright * (0.35f + 0.65f * near)));
    g.fillEllipse(juce::Rectangle(size, size).withCentre(at));
    if (near < 0.93f) continue;
    // The nearest have rays.
    const float ray = 5.0f + 3.0f * bright;
    g.drawLine(at.x - ray, at.y, at.x + ray, at.y, 0.7f);
    g.drawLine(at.x, at.y - ray, at.x, at.y + ray, 0.7f);
  }
}

void DrawHalo(juce::Graphics& g, juce::Point<float> centre, float radius, juce::Colour colour) {
  juce::ColourGradient light(colour, centre, colour.withAlpha(0.0f),
                             centre.translated(radius, 0.0f), true);
  light.addColour(0.4, colour.withMultipliedAlpha(0.42f));
  light.addColour(0.7, colour.withMultipliedAlpha(0.1f));
  g.setGradientFill(light);
  g.fillEllipse(juce::Rectangle(2.0f * radius, 2.0f * radius).withCentre(centre));
}

void Halo::Draw(juce::Graphics& g, juce::Point<float> centre, float radius, juce::Colour colour,
                float bright) {
  const int size = 2 * juce::roundToInt(std::ceil(radius));
  if (picture_.getWidth() != size * look::kScale) {
    picture_ = look::Canvas(size, size);
    juce::Graphics once(picture_);
    once.addTransform(juce::AffineTransform::scale(look::kScale));
    DrawHalo(once, juce::Point(size, size).toFloat() / 2.0f, radius, colour);
    picture_ = look::ForScreen(std::move(picture_));
  }
  // On a whole pixel, where it only has to be copied.
  const auto snap = [&](float at) {
    return std::round((at - static_cast<float>(size) / 2.0f) * look::kScale) / look::kScale;
  };
  g.setOpacity(bright);
  g.drawImageTransformed(
      picture_,
      juce::AffineTransform::scale(1.0f / look::kScale).translated(snap(centre.x), snap(centre.y)));
}

juce::Image MoonPicture(int size, juce::Colour pale, juce::Colour dark, float lit) {
  const auto area = juce::Rectangle<int>(size, size).toFloat();
  auto picture = look::Canvas(size, size);
  look::Draw(picture, {.area = area.reduced(1.0f),
                       .corner = area.getWidth(),
                       .bevel = 0.1f,
                       .gloss = 0.0f,
                       .texture = [=, radius = area.getWidth() / 2.0f](juce::Point<float> at) {
                         return look::Lunar(pale, dark, lit, at / radius);
                       }});
  return look::ForScreen(std::move(picture));
}

}  // namespace audio
