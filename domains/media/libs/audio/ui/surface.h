#ifndef DOMAINS_MEDIA_LIBS_AUDIO_UI_SURFACE_H
#define DOMAINS_MEDIA_LIBS_AUDIO_UI_SURFACE_H

#include <juce_graphics/juce_graphics.h>

#include <functional>

// Solid things, drawn into pictures ahead of time. One light, up and to the
// left as it is on the planet, shades them all.
namespace audio::look {

// A rounded block, seen from above. Sizes are in points, and the picture has
// kScale pixels to each.
struct Block {
  juce::Rectangle<float> area;
  float corner = 0.0f;
  float bevel = 1.0f;   // How far in the edge slopes.
  float dome = 0.0f;    // How much the whole face curves away, 0..1.
  bool sunk = false;    // Slopes down into the surface.
  juce::Colour face{};  // What its flat parts come out as, exactly.
  float gloss = 1.0f;   // How bright a highlight is.
  // If set, colours the top in place of `face`, at a place from its middle.
  std::function<juce::Colour(juce::Point<float>)> texture = nullptr;
};

inline constexpr float kScale = 2.0f;

juce::Image Canvas(int width, int height);
// One that is finished and will be drawn often, which macOS otherwise copies each time.
juce::Image ForScreen(juce::Image picture);

// Draws rows of a picture, several at once if there are many. Each has to be its own.
void EachRow(int from, int to, const std::function<void(int)>& draw);

void Draw(juce::Image& canvas, const Block& block);

// The shadow of a block standing `height` above the surface, where the block
// itself doesn't cover it.
void DrawShadow(juce::Image& canvas, const Block& block, float height, float strength);

// Light from under a block, falling to nothing `reach` beyond it.
void DrawGlow(juce::Image& canvas, const Block& block, juce::Colour colour, float reach);

// The shadow a hole's edges cast into it.
void DrawShade(juce::Image& canvas, const Block& hole, float depth, float strength);

// A block with sides, standing `height` tall. The shadow reaches `reach` times
// as far.
void DrawTall(juce::Image& canvas, const Block& block, float height, float shadow,
              float reach = 2.5f);

// How much of the pixel at (x, y) the block covers, 0..1.
float Coverage(const Block& block, int x, int y);

}  // namespace audio::look

#endif
