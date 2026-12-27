#include "domains/media/libs/audio/ui/backdrop.h"

#include <cmath>

#include "domains/media/libs/audio/ui/look.h"
#include "domains/media/libs/audio/ui/surface.h"

namespace audio::look {
namespace {

// Frosted glass: white, and how much of it.
const juce::Colour kPanel(0x8cffffff);
const juce::Colour kCard(0xb8ffffff);

}  // namespace

const juce::Image& Backdrop::Panel(const Layout& layout) {
  if (panel_.isValid() && layout_ == layout) return panel_;
  layout_ = layout;
  const auto picture = picture_();
  const auto paint = [&](juce::Image& canvas, const juce::Image& from) {
    juce::Graphics g(canvas);
    g.addTransform(juce::AffineTransform::scale(kScale));
    g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
    const auto size = layout.editor.toFloat();
    const float scale = size.getHeight() / static_cast<float>(from.getWidth());
    const float length = scale * static_cast<float>(from.getHeight());
    g.drawImageTransformed(from,
                           juce::AffineTransform::scale(scale)
                               .rotated(-juce::MathConstants<float>::halfPi)
                               .translated((size.getWidth() - length) / 2.0f, size.getHeight()));
  };
  auto sky = Canvas(layout.editor.getWidth(), layout.editor.getHeight());
  paint(sky, picture);
  panel_ = Canvas(layout.editor.getWidth(), layout.editor.getHeight());
  // Frosted, wherever the panel lets it through.
  const auto smaller = [&](int width) {
    return std::pair(width, width * picture.getHeight() / picture.getWidth());
  };
  const auto [w, h] = smaller(12);
  const auto [wide, high] = smaller(96);
  paint(panel_, picture.rescaled(w, h, juce::Graphics::highResamplingQuality)
                    .rescaled(wide, high, juce::Graphics::highResamplingQuality));

  Draw(panel_, {.area = layout.editor.toFloat(), .corner = 0.0f, .bevel = 3.0f, .face = kPanel});
  const Block window{.area = layout.window.toFloat(), .corner = 2.0f * kGrid};
  const Block frame{.area = window.area.expanded(5.0f),
                    .corner = window.corner + 5.0f,
                    .bevel = 2.5f,
                    .face = kCard};
  DrawTall(panel_, frame, 2.0f, 0.4f);
  for (const auto& area : layout.cards)
    DrawTall(panel_, {.area = area.toFloat(), .corner = 2.0f * kGrid, .bevel = 2.5f, .face = kCard},
             2.0f, 0.4f);

  const auto pixels = (layout.window.toFloat() * kScale).toNearestInt();
  glass_ = Canvas(layout.window.getWidth(), layout.window.getHeight());
  const Block pane{.area = window.area.withZeroOrigin(), .corner = window.corner};
  DrawShade(glass_, pane, 7.0f, 0.55f);
  juce::Image::BitmapData panel(panel_, juce::Image::BitmapData::readWrite);
  juce::Image::BitmapData behind(sky, juce::Image::BitmapData::readOnly);
  juce::Image::BitmapData glass(glass_, juce::Image::BitmapData::readWrite);
  const auto at = [](const juce::Image::BitmapData& data, int x, int y) {
    return reinterpret_cast<juce::PixelARGB*>(data.getPixelPointer(x, y));
  };
  for (int y = 0; y < pixels.getHeight(); ++y) {
    const float down = static_cast<float>(y) / static_cast<float>(pixels.getHeight());
    const auto shine = juce::Colours::white.withAlpha(0.16f * (1.0f - down)).getPixelARGB();
    for (int x = 0; x < pixels.getWidth(); ++x) {
      auto* const over = at(glass, x, y);
      auto* const under = at(panel, pixels.getX() + x, pixels.getY() + y);
      // Two slanted reflections, fading as they go down.
      const float along = (static_cast<float>(x) + 0.6f * static_cast<float>(y)) /
                          static_cast<float>(pixels.getWidth());
      if ((along > 0.14f && along < 0.27f) || (along > 0.29f && along < 0.315f)) over->blend(shine);
      // The panel shows round the corners, over anything that moves.
      const auto open = static_cast<juce::uint32>(std::lround(255.0f * Coverage(pane, x, y)));
      over->blend(*under, 255 - open);
      under->blend(*at(behind, pixels.getX() + x, pixels.getY() + y), open);
    }
  }
  return panel_;
}

}  // namespace audio::look
