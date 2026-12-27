#include "domains/media/apps/moono/surface.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <tuple>

namespace moono::look {
namespace {

struct Vector {
  float x, y, z;
};

Vector Unit(Vector v) {
  const float length = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
  return {v.x / length, v.y / length, v.z / length};
}

float Dot(Vector a, Vector b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

const Vector kLight = Unit({-0.55f, -0.75f, 0.95f});
const Vector kHalf = Unit({kLight.x, kLight.y, kLight.z + 1.0f});  // Between it and the eye.

float Smooth(float t) {
  t = std::clamp(t, 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}

struct Edge {
  float distance;  // To the outline, negative inside, in points.
  float x, y;      // The way out.
};

Edge ToEdge(const Block& block, float px, float py) {
  const auto centre = block.area.getCentre();
  const float x = px - centre.x, y = py - centre.y;
  const float corner =
      std::min(block.corner, std::min(block.area.getWidth(), block.area.getHeight()) / 2.0f);
  const float qx = std::abs(x) - block.area.getWidth() / 2.0f + corner;
  const float qy = std::abs(y) - block.area.getHeight() / 2.0f + corner;
  const float sx = x < 0.0f ? -1.0f : 1.0f, sy = y < 0.0f ? -1.0f : 1.0f;
  if (qx > 0.0f && qy > 0.0f) {
    const float length = std::max(std::hypot(qx, qy), 1e-6f);
    return {length - corner, sx * qx / length, sy * qy / length};
  }
  if (qx > qy) return {qx - corner, sx, 0.0f};
  return {qy - corner, 0.0f, sy};
}

float Hash(int x, int y) {
  auto n = static_cast<std::uint32_t>(x) * 374761393u + static_cast<std::uint32_t>(y) * 668265263u;
  n = (n ^ (n >> 13)) * 1274126177u;
  return static_cast<float>((n ^ (n >> 16)) & 0xffffu) / 65535.0f - 0.5f;
}

// Noise that changes slowly with x and at once with y.
float Streak(float x, int y) {
  const float cell = std::floor(x);
  const int i = static_cast<int>(cell);
  const float t = Smooth(x - cell);
  return Hash(i, y) * (1.0f - t) + Hash(i + 1, y) * t;
}

float Brushing(const Block& block, int px, int py) {
  if (block.spun) {
    const auto centre = block.area.getCentre() * kScale;
    const float x = static_cast<float>(px) + 0.5f - centre.x;
    const float y = static_cast<float>(py) + 0.5f - centre.y;
    // Two bright fans, as on a turned knob, where the brushing faces the light.
    const float angle = std::atan2(y, x) - std::atan2(kLight.y, kLight.x);
    const float fan = std::cos(2.0f * angle);
    return 1.2f * fan + 0.5f * Hash(0, static_cast<int>(std::hypot(x, y) * 1.5f));
  }
  return 0.6f * Streak(static_cast<float>(px) / 90.0f, py) +
         0.6f * Streak(static_cast<float>(px) / 23.0f, py + 7919);
}

void Blend(juce::Image::BitmapData& pixels, int x, int y, float r, float g, float b, float alpha) {
  const float a = std::clamp(alpha, 0.0f, 1.0f);
  const auto byte = [a](float v) {
    return static_cast<juce::uint8>(std::lround(255.0f * a * std::clamp(v, 0.0f, 1.0f)));
  };
  const juce::PixelARGB colour(static_cast<juce::uint8>(std::lround(255.0f * a)), byte(r), byte(g),
                               byte(b));
  reinterpret_cast<juce::PixelARGB*>(pixels.getPixelPointer(x, y))->blend(colour);
}

template <typename Shade>
void EachPixel(juce::Image& canvas, juce::Rectangle<float> area, Shade shade) {
  const auto box =
      (area * kScale).getSmallestIntegerContainer().getIntersection(canvas.getBounds());
  juce::Image::BitmapData pixels(canvas, juce::Image::BitmapData::readWrite);
  for (int y = box.getY(); y < box.getBottom(); ++y)
    for (int x = box.getX(); x < box.getRight(); ++x)
      shade(pixels, x, y, (static_cast<float>(x) + 0.5f) / kScale,
            (static_cast<float>(y) + 0.5f) / kScale);
}

}  // namespace

juce::Image Canvas(int width, int height) {
  return {juce::Image::ARGB, juce::roundToInt(static_cast<float>(width) * kScale),
          juce::roundToInt(static_cast<float>(height) * kScale), true, juce::SoftwareImageType()};
}

float Coverage(const Block& block, int x, int y) {
  const auto edge = ToEdge(block, (static_cast<float>(x) + 0.5f) / kScale,
                           (static_cast<float>(y) + 0.5f) / kScale);
  return std::clamp(0.5f - edge.distance * kScale, 0.0f, 1.0f);
}

namespace {

// Leaves out what `above`, if anything, will cover.
void DrawAround(juce::Image& canvas, const Block& block, const Block* above) {
  const float radius = std::min(block.area.getWidth(), block.area.getHeight()) / 2.0f;
  const float flat_highlight = std::pow(kHalf.z, block.sharpness);
  const float red = block.face.getFloatRed(), green = block.face.getFloatGreen(),
              blue = block.face.getFloatBlue(), alpha = block.face.getFloatAlpha();
  EachPixel(canvas, block.area.expanded(1.0f), [&](auto& pixels, int x, int y, float px, float py) {
    const auto edge = ToEdge(block, px, py);
    const float cover = std::clamp(0.5f - edge.distance * kScale, 0.0f, 1.0f);
    if (cover <= 0.0f) return;
    const float seen = cover * (above == nullptr ? 1.0f : 1.0f - Coverage(*above, x, y));
    if (seen <= 0.0f) return;
    float light = 1.0f, highlight = 0.0f;
    if (block.dome > 0.0f || edge.distance > -block.bevel) {
      const float slope = std::clamp(1.0f + edge.distance / block.bevel, 0.0f, 1.0f);
      const float curve = std::clamp(1.0f + edge.distance / radius, 0.0f, 1.0f);
      const float tilt = (slope * slope + block.dome * curve) * (block.sunk ? -1.0f : 1.0f);
      const auto normal = Unit({edge.x * tilt, edge.y * tilt, 1.0f});
      light = 0.5f + 0.5f * std::max(Dot(normal, kLight), 0.0f) / kLight.z;
      highlight =
          block.gloss *
          std::max(std::pow(std::max(Dot(normal, kHalf), 0.0f), block.sharpness) - flat_highlight,
                   0.0f);
    }
    const float brushed = block.grain > 0.0f ? block.grain * Brushing(block, x, y) : 0.0f;
    const auto lit = [&](float value) { return value * light + highlight + brushed; };
    Blend(pixels, x, y, lit(red), lit(green), lit(blue), seen * alpha);
  });
}

}  // namespace

void Draw(juce::Image& canvas, const Block& block) { DrawAround(canvas, block, nullptr); }

void DrawShadow(juce::Image& canvas, const Block& block, float height, float strength) {
  auto shadow = block;
  // A close, dark one where it stands, and a long, soft one across the surface.
  for (const auto& [reach, blur, share] : {std::tuple{0.25f, 0.5f, 0.45f}, {0.8f, 1.3f, 0.55f}}) {
    shadow.area = block.area.translated(-kLight.x * height * reach, -kLight.y * height * reach);
    const float soft = std::max(height * blur, 0.5f);
    EachPixel(canvas, shadow.area.expanded(soft),
              [&, share = share](auto& pixels, int x, int y, float px, float py) {
                const float bare = 1.0f - Coverage(block, x, y);
                if (bare <= 0.0f) return;
                const float distance = ToEdge(shadow, px, py).distance;
                const float dark = Smooth((soft - distance) / (2.0f * soft));
                Blend(pixels, x, y, 0.10f, 0.07f, 0.24f, strength * share * dark * bare);
              });
  }
}

void DrawShade(juce::Image& canvas, const Block& hole, float depth, float strength) {
  auto lit = hole;
  lit.area = hole.area.translated(-kLight.x * depth, -kLight.y * depth);
  EachPixel(canvas, hole.area, [&](auto& pixels, int x, int y, float px, float py) {
    const float dark = Smooth((ToEdge(lit, px, py).distance + depth) / (2.0f * depth));
    Blend(pixels, x, y, 0.10f, 0.07f, 0.24f, strength * dark * Coverage(hole, x, y));
  });
}

void DrawTall(juce::Image& canvas, const Block& block, float height, float shadow, float reach) {
  DrawShadow(canvas, block, reach * height, shadow);
  auto side = block;
  side.gloss = 0.0f;
  side.dome = 0.0f;
  // Darker, and nearer the shadows' violet.
  side.face =
      block.face.interpolatedWith(juce::Colour(0xff7a6fae), 0.55f).withAlpha(block.face.getAlpha());
  side.area = block.area.withBottom(block.area.getBottom() + height);
  DrawAround(canvas, side, &block);
  Draw(canvas, block);
}

}  // namespace moono::look
