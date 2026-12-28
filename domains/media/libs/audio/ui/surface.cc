#include "domains/media/libs/audio/ui/surface.h"

#include <algorithm>
#include <cmath>
#include <system_error>
#include <thread>
#include <tuple>
#include <vector>

namespace audio::look {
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
constexpr float kSharpness = 70.0f;                                // How small a highlight is.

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
  EachRow(box.getY(), box.getBottom(), [&](int y) {
    for (int x = box.getX(); x < box.getRight(); ++x)
      shade(pixels, x, y, (static_cast<float>(x) + 0.5f) / kScale,
            (static_cast<float>(y) + 0.5f) / kScale);
  });
}

}  // namespace

void EachRow(int from, int to, const std::function<void(int)>& draw) {
  constexpr int kFew = 128;  // Not worth a thread.
  const int threads = std::min(
      (to - from) / kFew, std::clamp(static_cast<int>(std::thread::hardware_concurrency()), 1, 8));
  const auto share = [=, &draw](int first) {
    for (int y = from + first; y < to; y += std::max(threads, 1)) draw(y);
  };
  std::vector<std::thread> others;
  for (int i = 1; i < threads; ++i) {
    try {
      others.emplace_back(share, i);
    } catch (const std::system_error&) {  // No more threads to be had.
      share(i);
    }
  }
  share(0);
  for (auto& other : others) other.join();
}

juce::Image ForScreen(juce::Image picture) { return juce::NativeImageType().convert(picture); }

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
  const float flat_highlight = std::pow(kHalf.z, kSharpness);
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
          std::max(std::pow(std::max(Dot(normal, kHalf), 0.0f), kSharpness) - flat_highlight, 0.0f);
    }
    const auto lit = [&](float value) { return value * light + highlight; };
    const auto face = block.texture == nullptr
                          ? block.face
                          : block.texture(juce::Point<float>(px, py) - block.area.getCentre());
    Blend(pixels, x, y, lit(face.getFloatRed()), lit(face.getFloatGreen()),
          lit(face.getFloatBlue()), seen * face.getFloatAlpha());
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

void DrawGlow(juce::Image& canvas, const Block& block, juce::Colour colour, float reach) {
  EachPixel(
      canvas, block.area.expanded(reach), [&](auto& pixels, int x, int y, float px, float py) {
        const float near = 1.0f - std::max(ToEdge(block, px, py).distance, 0.0f) / reach;
        if (near <= 0.0f) return;
        Blend(pixels, x, y, colour.getFloatRed(), colour.getFloatGreen(), colour.getFloatBlue(),
              colour.getFloatAlpha() * near * near * (1.0f - Coverage(block, x, y)));
      });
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
  side.texture = nullptr;
  // Darker, and nearer the shadows' violet.
  side.face =
      block.face.interpolatedWith(juce::Colour(0xff7a6fae), 0.55f).withAlpha(block.face.getAlpha());
  side.area = block.area.withBottom(block.area.getBottom() + height);
  DrawAround(canvas, side, &block);
  Draw(canvas, block);
}

}  // namespace audio::look
