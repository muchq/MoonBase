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

juce::Colour Times(juce::Colour colour, float light) {
  return juce::Colour::fromFloatRGBA(colour.getFloatRed() * light, colour.getFloatGreen() * light,
                                     colour.getFloatBlue() * light, colour.getFloatAlpha());
}

// A speck for every pixel.
float Grain(juce::Point<float> at) {
  return Hash(static_cast<int>(std::floor(2.0f * at.x)), static_cast<int>(std::floor(2.0f * at.y)));
}

// The height of the ground on a moon, with craters of about one size, to a cell.
float Craters(juce::Point<float> at) {
  const int x = static_cast<int>(std::floor(at.x)), y = static_cast<int>(std::floor(at.y));
  float height = 0.0f;
  for (int i = x - 1; i <= x + 1; ++i)
    for (int j = y - 1; j <= y + 1; ++j) {
      const float size = Hash(i + 77, j + 5);
      if (size < 0.52f) continue;
      const juce::Point<float> middle(static_cast<float>(i) + 0.2f + 0.6f * Hash(i, j),
                                      static_cast<float>(j) + 0.2f + 0.6f * Hash(i + 31, j + 17));
      const float radius = 0.08f + 0.36f * size * size * size;
      const float out = at.getDistanceFrom(middle) / radius;
      if (out > 1.6f) continue;
      const float rim = (out - 1.0f) / 0.2f;
      height += radius * (0.16f * std::min(out * out - 1.0f, 0.0f) + 0.1f * std::exp(-rim * rim));
    }
  return height;
}

}  // namespace

juce::Colour Lunar(juce::Colour pale, juce::Colour dark, float lit, juce::Point<float> at) {
  const float out = std::min(at.getDistanceFromOrigin(), 1.0f);
  const float toward = std::sqrt(1.0f - out * out);
  // Flattened out, so that craters are foreshortened at the edge.
  const auto ground = out < 1e-4f ? at : at * (std::asin(out) / out);
  const auto height = [](juce::Point<float> place) {
    const auto far = place + juce::Point<float>(40.0f, 40.0f);
    return Craters(far * 1.9f) / 1.9f + Craters(far * 4.3f) / 4.3f + Craters(far * 9.0f) / 9.0f;
  };
  constexpr float kStep = 0.006f;
  const float here = height(ground);
  const float right = (height(ground.translated(kStep, 0.0f)) - here) / kStep;
  const float down = (height(ground.translated(0.0f, kStep)) - here) / kStep;
  // The sun goes round behind it as less of it is lit.
  const float round = juce::MathConstants<float>::pi * (1.0f - lit);
  const float side = std::sin(round);
  const float x = -0.88f * side, y = -0.47f * side, z = std::cos(round);
  const float sun = (at.x - right * toward) * x + (at.y - down * toward) * y + toward * z;
  const float seas = Wisps(ground * 1.7f + juce::Point<float>(12.0f, 30.0f));
  const auto rock = Times(pale, std::clamp(1.75f - 1.6f * seas, 0.62f, 1.0f));
  // A little light comes back from behind, round the edge.
  const float rim = 0.22f * out * out * out * out * out * out;
  return Mix(dark, rock, 1.35f * std::max(sun, 0.0f) + 0.05f + rim);
}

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

juce::Colour Bakelite(juce::Colour colour, juce::Point<float> at) {
  const float out = at.getDistanceFromOrigin();
  if (out > 0.74f) {
    const float ridge = 0.5f + 0.5f * std::sin(28.0f * std::atan2(at.y, at.x));
    return Times(Mix(colour, juce::Colour(0xff1a140e), 0.45f), 0.55f + 0.75f * ridge);
  }
  const float worn = Wisps(at * 2.4f + juce::Point<float>(9.0f, 9.0f));
  const auto face = Times(Mix(colour, juce::Colour(0xff4a3a28), 0.12f),
                          (out > 0.68f ? 0.6f : 0.92f) + 0.16f * worn);
  const bool scratched = Noise({3.0f * at.x + 26.0f * at.y + 60.0f, 2.0f * at.y + 40.0f}) > 0.86f;
  return scratched ? Mix(face, juce::Colour(0xfff0e0c0), 0.22f) : face;
}

juce::Colour Steel(juce::Colour colour, juce::Point<float> at) {
  const float grain = 0.6f * Noise({0.03f * at.x + 30.0f, 2.2f * at.y + 40.0f}) +
                      0.4f * Noise({0.1f * at.x + 9.0f, 4.0f * at.y + 70.0f});
  return Times(colour, 0.86f + 0.28f * grain);
}

juce::Colour Rust(juce::Point<float> at) {
  const float patches = Wisps(at / 70.0f + juce::Point<float>(31.0f, 12.0f));
  const float scale = Wisps(at / 7.0f + juce::Point<float>(3.0f, 90.0f));
  const float age = 0.825f * patches + 0.675f * scale - 0.28f;
  auto rust = Mix(juce::Colour(0xff2a130b), juce::Colour(0xff7a3414), 1.6f * age);
  rust = Mix(rust, juce::Colour(0xffb8561f), 3.0f * (age - 0.5f));
  return Times(rust, 0.6f + 0.2f * Grain(at));
}

juce::Colour Warning(juce::Point<float> at) {
  const float worn = 0.6f * Wisps(at / 30.0f + juce::Point<float>(80.0f, 20.0f)) +
                     0.4f * Wisps(at / 7.0f + juce::Point<float>(110.0f, 60.0f));
  if (worn > 0.56f) return Rust(at);
  const float stripe = (at.x + at.y) / 56.0f;
  const bool black = stripe - std::floor(stripe) < 0.5f;
  return Times(juce::Colour(black ? 0xff1d1a14 : 0xffd9a021), 0.72f + 0.5f * worn);
}

juce::Colour Chipped(juce::Colour paint, juce::Point<float> at, juce::Point<float> size) {
  const auto place = at + size * 0.85f + juce::Point<float>(700.0f, 700.0f);  // Unlike its like.
  const float x = size.x / 2.0f - std::abs(at.x), y = size.y / 2.0f - std::abs(at.y);
  if (std::min(x, y) < 7.0f) {
    const float wear = 0.6f * Wisps(place / 34.0f) + 0.4f * Wisps(place / 9.0f);
    const float eaten = wear + 0.46f * std::exp(-std::min(x, y) / 3.2f) +
                        0.2f * std::exp(-std::hypot(x, y) / 16.0f);
    if (eaten > 0.8f) return Rust(place);
    if (eaten > 0.788f) return juce::Colour(0xff1c0f09);
    if (eaten > 0.765f) return Mix(paint, juce::Colour(0xffb9b795), 0.55f);  // The primer.
  }
  const float grime = Wisps({place.x / 90.0f, place.y / 60.0f});
  // Rust runs down from the top.
  const float run = Noise({place.x / 5.0f, 3.0f}) * Noise({place.x / 19.0f, 8.0f});
  const float drip = 1.3f * (run - 0.3f) * std::exp(-(at.y + size.y / 2.0f) / 34.0f);
  return Mix(Times(paint, 0.76f + 0.3f * grime + 0.05f * Grain(place)), juce::Colour(0xff6a3216),
             std::min(drip, 0.6f));
}

juce::Colour Phosphor(juce::Point<float> at, juce::Point<float> size) {
  constexpr float kAcross = 80.0f, kDown = 40.0f;  // Between lines.
  const auto on = [](float place, float step) {
    return place - step * std::floor(place / step) < 1.0f;
  };
  const bool line = on(at.x, kAcross) || on(at.y, kDown);
  const bool tick = (std::abs(at.y) < 4.0f && on(at.x, kAcross / 5.0f)) ||
                    (std::abs(at.x) < 4.0f && on(at.y, kDown / 5.0f));
  const float lit = 1.0f - 0.55f * std::pow(std::abs(2.0f * at.x / size.x), 4.0f) -
                    0.4f * std::pow(std::abs(2.0f * at.y / size.y), 4.0f);
  const auto screen = Mix(juce::Colour(0xff0d0b05), juce::Colour(0xff3a2a0a), lit);
  return Times(line || tick ? Mix(screen, juce::Colour(0xffc98a20), 0.32f) : screen,
               on(at.y, 3.0f) ? 0.86f : 1.0f);
}

}  // namespace audio::look
