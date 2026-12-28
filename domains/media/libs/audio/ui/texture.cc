#include "domains/media/libs/audio/ui/texture.h"

#include <algorithm>
#include <cmath>

namespace audio::look {
namespace {

// The same for the same whole numbers, 0..1.
float Hash(int x, int y) {
  auto h = static_cast<juce::uint32>(x) * 374761393u + static_cast<juce::uint32>(y) * 668265263u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return static_cast<float>((h ^ (h >> 16)) & 0xffffu) / 65535.0f;
}

// Smooth between them.
float Noise(juce::Point<float> at) {
  const int x = static_cast<int>(std::floor(at.x)), y = static_cast<int>(std::floor(at.y));
  const auto ease = [](float t) { return t * t * (3.0f - 2.0f * t); };
  const float across = ease(at.x - std::floor(at.x)), down = ease(at.y - std::floor(at.y));
  return std::lerp(std::lerp(Hash(x, y), Hash(x + 1, y), across),
                   std::lerp(Hash(x, y + 1), Hash(x + 1, y + 1), across), down);
}

// Finer and finer noise, about 0.5.
float Wisps(juce::Point<float> at) {
  float sum = 0.0f;
  for (float share : {0.5f, 0.27f, 0.15f, 0.08f}) {
    sum += share * Noise(at);
    at = at * 2.1f + juce::Point<float>(7.0f, 3.0f);
  }
  return sum;
}

juce::Colour Mix(juce::Colour from, juce::Colour to, float share) {
  return from.interpolatedWith(to, std::clamp(share, 0.0f, 1.0f));
}

}  // namespace

juce::Colour Planet(juce::Colour colour, juce::Point<float> at) {
  const auto dark = Mix(colour, juce::Colour(0xff3a0a90), 0.65f);
  const auto pale = Mix(colour, juce::Colour(0xfffff0c0), 0.5f);
  at = at.rotatedAboutOrigin(0.4f);  // Leans as the one in the window does.
  const float warp = Wisps({1.6f * at.x + 4.0f, 3.0f * at.y + 4.0f}) - 0.5f;
  const float latitude = std::asin(std::clamp(at.y, -1.0f, 1.0f));
  const float band = 0.5f + 0.5f * std::sin(7.5f * latitude + 5.0f * warp + 1.0f);
  const auto bands = Mix(Mix(dark, colour, 1.4f * band), pale, 2.4f * (band - 0.62f));
  // One storm.
  return Mix(bands, pale, 1.2f - 6.0f * std::hypot(at.x - 0.25f, 2.0f * (at.y - 0.35f)));
}

juce::Colour Cloud(juce::Colour colour, juce::Point<float> at) {
  const float warp = Wisps(at * 0.045f + juce::Point<float>(20.0f, 20.0f));
  const float band = 0.5f + 0.5f * std::sin(0.16f * at.y + 0.02f * at.x + 9.0f * warp);
  return Mix(colour, juce::Colour(0xff7a1e7e), 0.7f * band);
}

}  // namespace audio::look
