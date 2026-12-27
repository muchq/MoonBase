#ifndef DOMAINS_MEDIA_APPS_MOONO_SURFACE_H
#define DOMAINS_MEDIA_APPS_MOONO_SURFACE_H

#include <juce_graphics/juce_graphics.h>

// Solid things, drawn into pictures ahead of time. One light, up and to the
// left as it is on the planet, shades them all.
namespace moono::look {

enum class Material : juce::uint8 { kEnamel, kGlass, kMetal };

// A rounded block, seen from above. Sizes are in points, and the picture has
// kScale pixels to each.
struct Block {
  juce::Rectangle<float> area;
  float corner = 0.0f;
  float bevel = 1.0f;       // How far in the edge slopes.
  float dome = 0.0f;        // How much the whole face curves away, 0..1.
  bool sunk = false;        // Slopes down into the surface.
  juce::Colour face{};      // What its flat parts come out as, exactly.
  float gloss = 0.5f;       // How bright a highlight is.
  float sharpness = 24.0f;  // How small one is.
  float grain = 0.0f;       // How deep the brushing is.
  bool spun = false;        // Brushed in circles, not lines.
};

inline constexpr float kScale = 2.0f;

juce::Image Canvas(int width, int height);

void Draw(juce::Image& canvas, const Block& block);

// The shadow of a block standing `height` above the surface, where the block
// itself doesn't cover it.
void DrawShadow(juce::Image& canvas, const Block& block, float height, float strength);

// The shadow a hole's edges cast into it.
void DrawShade(juce::Image& canvas, const Block& hole, float depth, float strength);

// A block with sides, standing `height` tall. The shadow reaches `reach` times
// as far.
void DrawTall(juce::Image& canvas, const Block& block, float height, float shadow,
              float reach = 2.5f);

// How much of the pixel at (x, y) the block covers, 0..1.
float Coverage(const Block& block, int x, int y);

}  // namespace moono::look

#endif
