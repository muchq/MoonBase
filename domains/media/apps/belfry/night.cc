#include "domains/media/apps/belfry/night.h"

#include <algorithm>
#include <cmath>

#include "domains/media/libs/audio/ui/texture.h"

namespace belfry {
namespace {

using audio::look::Hash;

float Grain(juce::Point<float> at) {
  const auto cell = [&](float scale) {
    return Hash(static_cast<int>(std::floor(scale * at.x)),
                static_cast<int>(std::floor(scale * at.y)));
  };
  return 0.5f * cell(2.0f) + 0.5f * cell(0.6f);
}

// The same way up as the tower, for a height of 1.
juce::Path BellPath() {
  juce::Path bell;
  bell.startNewSubPath(-0.16f, 0.1f);
  bell.cubicTo(-0.1f, 0.03f, 0.1f, 0.03f, 0.16f, 0.1f);
  bell.cubicTo(0.3f, 0.2f, 0.24f, 0.6f, 0.36f, 0.78f);
  bell.lineTo(0.44f, 0.88f);
  bell.quadraticTo(0.0f, 0.98f, -0.44f, 0.88f);
  bell.lineTo(-0.36f, 0.78f);
  bell.cubicTo(-0.24f, 0.6f, -0.3f, 0.2f, -0.16f, 0.1f);
  bell.closeSubPath();
  return bell;
}

}  // namespace

// Its rows run up the picture, which is laid on its side.
juce::Image Masonry(int width, int height) {
  constexpr int kRow = 45, kLong = 96;
  juce::Image wall(juce::Image::RGB, width, height, false, juce::SoftwareImageType());
  juce::Image::BitmapData pixels(wall, juce::Image::BitmapData::writeOnly);
  for (int y = 0; y < height; ++y)
    for (int x = 0; x < width; ++x) {
      const int row = x / kRow;
      const int along = y + (row % 2) * kLong / 2 + static_cast<int>(20.0f * Hash(row, 3));
      const int stone = along / kLong;
      const int edge =
          std::min({x % kRow, kRow - 1 - x % kRow, along % kLong, kLong - 1 - along % kLong});
      const float worn = 2.0f * Hash(x / 5, y / 5);
      const float face = 0.15f + 0.05f * Hash(row + 11, stone + 5) + 0.03f * Hash(x, y);
      const float light = static_cast<float>(edge) < 1.5f + worn ? 0.075f : face;
      pixels.setPixelColour(
          x, y, juce::Colour::fromFloatRGBA(1.04f * light, 0.86f * light, 1.34f * light, 1.0f));
    }
  return wall;
}

juce::Colour Turned(juce::Colour colour, juce::Point<float> at) {
  const float out = at.getDistanceFromOrigin();
  const float ring = 0.5f + 0.5f * std::cos(24.0f * out);
  const float sheen = std::abs(std::sin(std::atan2(at.y, at.x) + 0.8f));
  return colour.withMultipliedBrightness(0.72f + 0.12f * ring + 0.2f * sheen * sheen);
}

juce::Colour Stone(juce::Colour colour, juce::Point<float> at) {
  return colour.brighter(0.16f * Grain(at + juce::Point<float>(900.0f, 900.0f)));
}

void DrawSky(juce::Graphics& g, juce::Rectangle<float> area) {
  juce::ColourGradient dusk(juce::Colour(0xff1d1440), area.getTopLeft(), juce::Colour(0xfff08a4b),
                            area.getBottomLeft(), false);
  dusk.addColour(0.45, juce::Colour(0xff55296f));
  dusk.addColour(0.75, juce::Colour(0xffb04a6d));
  g.setGradientFill(dusk);
  g.fillRect(area);
}

juce::Path BatPath(float flap) {
  juce::Path bat;
  const float tip = -0.16f * flap;
  for (float side : {-1.0f, 1.0f}) {
    const auto at = [&](float x, float y) { return juce::Point<float>(side * x, y); };
    bat.startNewSubPath(at(0.0f, -0.06f));
    bat.quadraticTo(at(0.14f, -0.13f + 0.3f * tip), at(0.24f, -0.12f + tip));  // To the wrist.
    bat.quadraticTo(at(0.4f, -0.1f + 1.1f * tip), at(0.5f, 0.06f + 1.2f * tip));
    // The wing hangs in scallops between its fingers.
    bat.quadraticTo(at(0.4f, 0.0f + 0.8f * tip), at(0.34f, 0.1f + 0.7f * tip));
    bat.quadraticTo(at(0.25f, 0.03f + 0.5f * tip), at(0.17f, 0.12f + 0.3f * tip));
    bat.quadraticTo(at(0.09f, 0.06f), at(0.0f, 0.15f));
    bat.closeSubPath();
    bat.addTriangle(at(0.0f, -0.1f), at(0.055f, -0.19f), at(0.065f, -0.07f));
  }
  bat.addEllipse(-0.06f, -0.13f, 0.12f, 0.24f);
  return bat;
}

juce::Rectangle<float> BellArea(juce::Point<float> from, float height) {
  return {from.x - 0.44f * height, from.y, 0.88f * height, height};
}

void DrawBell(juce::Graphics& g, juce::Point<float> from, float height, float angle) {
  const juce::Graphics::ScopedSaveState state(g);
  g.addTransform(juce::AffineTransform::scale(height).rotated(angle).translated(from));
  // The clapper is late.
  g.setColour(kInk);
  const float swing = -0.35f * angle;
  g.fillEllipse(juce::Rectangle<float>(0.17f, 0.17f).withCentre({0.55f * swing, 0.94f}));
  g.fillRoundedRectangle(-0.07f, -0.03f, 0.14f, 0.14f, 0.04f);
  const auto bell = BellPath();
  juce::ColourGradient metal(kBronze.darker(0.75f), {-0.42f, 0.0f}, kBronze.darker(1.1f),
                             {0.42f, 0.0f}, false);
  metal.addColour(0.32, kBronze.brighter(0.55f));
  metal.addColour(0.55, kBronze);
  g.setGradientFill(metal);
  g.fillPath(bell);
  g.reduceClipRegion(bell);
  g.setColour(kInk.withAlpha(0.35f));
  for (float y : {0.24f, 0.29f, 0.7f}) g.fillRect(juce::Rectangle<float>(-0.5f, y, 1.0f, 0.018f));
  g.setColour(juce::Colours::white.withAlpha(0.18f));
  g.fillRect(juce::Rectangle<float>(-0.5f, 0.785f, 1.0f, 0.02f));
}

}  // namespace belfry
