#include "domains/media/apps/hopscotch/chalk.h"

#include <algorithm>
#include <cmath>

namespace hopscotch {
namespace {

// The same for the same whole numbers, 0..1.
float Hash(int x, int y) {
  auto h = static_cast<juce::uint32>(x) * 374761393u + static_cast<juce::uint32>(y) * 668265263u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return static_cast<float>((h ^ (h >> 16)) & 0xffffu) / 65535.0f;
}
// A speck for every pixel, and a coarser one round it.
float Grain(juce::Point<float> at) {
  const auto cell = [&](float scale) {
    return Hash(static_cast<int>(std::floor(scale * at.x)),
                static_cast<int>(std::floor(scale * at.y)));
  };
  return 0.6f * cell(2.0f) + 0.4f * cell(0.8f);
}

juce::FillType Chalk(juce::Colour colour) {
  constexpr int kTile = 128;
  juce::Image tile(juce::Image::ARGB, kTile, kTile, true, juce::SoftwareImageType());
  juce::Image::BitmapData pixels(tile, juce::Image::BitmapData::writeOnly);
  for (int y = 0; y < kTile; ++y)
    for (int x = 0; x < kTile; ++x) {
      const float grain = Grain({static_cast<float>(x) / 2.0f, static_cast<float>(y) / 2.0f});
      pixels.setPixelColour(
          x, y, colour.withMultipliedAlpha(std::clamp(1.7f * grain + 0.25f, 0.0f, 1.0f)));
    }
  return {tile, juce::AffineTransform::scale(0.5f)};
}

}  // namespace

Box::Box() : white_(Chalk(kWhite)) { std::ranges::transform(kSticks, sticks_.begin(), Chalk); }

juce::Colour Cap(juce::Colour colour, juce::Point<float> at) {
  const float worn = Grain(at * 22.0f + juce::Point<float>(50.0f, 50.0f));
  return colour.withMultipliedBrightness(0.8f + 0.25f * worn);
}

juce::Colour Slate(juce::Colour colour, juce::Point<float> at) {
  return colour.brighter(0.12f * Grain(at + juce::Point<float>(900.0f, 900.0f)));
}

juce::Image Tarmac(int width, int height) {
  juce::Image ground(juce::Image::RGB, width, height, false, juce::SoftwareImageType());
  juce::Image::BitmapData pixels(ground, juce::Image::BitmapData::writeOnly);
  for (int y = 0; y < height; ++y)
    for (int x = 0; x < width; ++x) {
      const float stones = Hash(x, y), patches = Hash(x / 3 + 7, y / 3 + 7);
      const float light =
          0.19f + 0.05f * stones + 0.03f * patches + (stones > 0.985f ? 0.16f : 0.0f);
      pixels.setPixelColour(x, y,
                            juce::Colour::fromFloatRGBA(0.92f * light, light, 1.12f * light, 1.0f));
    }
  return ground;
}

void DrawStone(juce::Graphics& g, juce::Point<float> middle, float size, juce::Colour colour) {
  const auto body = juce::Rectangle<float>(size, 0.82f * size).withCentre(middle);
  g.setColour(juce::Colours::black.withAlpha(0.35f));
  g.fillEllipse(body.translated(0.06f * size, 0.12f * size));
  g.setGradientFill({colour.brighter(0.5f), body.getRelativePoint(0.3f, 0.2f), colour.darker(0.35f),
                     body.getBottomRight(), true});
  g.fillEllipse(body);
}

}  // namespace hopscotch
