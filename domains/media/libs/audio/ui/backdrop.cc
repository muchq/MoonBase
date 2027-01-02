#include "domains/media/libs/audio/ui/backdrop.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <system_error>
#include <utility>

#include "domains/media/libs/audio/ui/surface.h"

namespace audio::look {

namespace {

Block Whole(juce::Rectangle<int> area, float corner, juce::Colour face) {
  return {.area = area.toFloat(), .corner = corner, .bevel = 2.5f, .face = face};
}

void DrawScrew(juce::Image& canvas, juce::Point<float> at) {
  DrawTall(canvas,
           {.area = juce::Rectangle<float>(8.0f, 8.0f).withCentre(at),
            .corner = 8.0f,
            .bevel = 2.0f,
            .dome = 0.5f,
            .face = juce::Colour(0xff8d8672)},
           1.0f, 0.6f);
  juce::Graphics g(canvas);
  g.addTransform(juce::AffineTransform::scale(kScale));
  g.setColour(juce::Colour(0xff1a140e));
  const float turn = 1.7f * at.x + at.y;
  g.drawLine({at.getPointOnCircumference(3.4f, turn),
              at.getPointOnCircumference(3.4f, turn + juce::MathConstants<float>::pi)},
             1.5f);
}

}  // namespace

juce::Image Backdrop::DrawGlass() {
  const auto picture = picture_();
  const auto paint = [&](juce::Image& canvas, const juce::Image& from) {
    juce::Graphics g(canvas);
    g.addTransform(juce::AffineTransform::scale(kScale));
    g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
    const auto size = layout_.editor.toFloat();
    const float height = std::max(size.getHeight(), static_cast<float>(layout_.tallest));
    const float scale = height / static_cast<float>(from.getWidth());
    const float length = scale * static_cast<float>(from.getHeight());
    g.drawImageTransformed(from, juce::AffineTransform::scale(scale)
                                     .rotated(-juce::MathConstants<float>::halfPi)
                                     .translated((size.getWidth() - length) / 2.0f, height));
  };
  auto sky = Canvas(layout_.editor.getWidth(), layout_.editor.getHeight());
  paint(sky, picture);
  // Frosted, wherever the panel lets it through.
  const auto smaller = [&](int width) {
    return std::pair(width, width * picture.getHeight() / picture.getWidth());
  };
  const auto [w, h] = smaller(12);
  const auto [wide, high] = smaller(96);
  paint(panel_, picture.rescaled(w, h, juce::Graphics::highResamplingQuality)
                    .rescaled(wide, high, juce::Graphics::highResamplingQuality));
  Draw(panel_,
       {.area = layout_.editor.toFloat(), .corner = 0.0f, .bevel = 3.0f, .face = theme_.panel});
  for (const auto& area : layout_.cards)
    DrawTall(panel_, Whole(area, 2.0f * kGrid, theme_.card), 2.0f, 0.4f);
  return sky;
}

juce::Image Backdrop::DrawMetal() {
  auto sheet = Whole(layout_.editor, 0.0f, theme_.card);
  // It is slow to draw, so not where a plate will be, short of the edge that rusts through.
  const auto middle = sheet.area.getCentre();
  const float steady =
      static_cast<float>(std::max(layout_.editor.getHeight(), layout_.tallest)) / 2;
  sheet.texture = [&](juce::Point<float> at) {
    const auto covers = [&](const juce::Rectangle<int>& plate) {
      return plate.toFloat().reduced(8.0f).contains(at + middle);
    };
    const bool hidden = covers(layout_.window) || std::ranges::any_of(layout_.cards, covers);
    return hidden ? theme_.card : Rust(at + middle - juce::Point(middle.x, steady));
  };
  Draw(panel_, sheet);
  // Stripes from the presets to the corner.
  const int left = layout_.bar.getRight() + 3 * kGrid;
  auto stripes = Whole({left, 0, layout_.editor.getWidth() - left, layout_.window.getY() - kGrid},
                       0.0f, theme_.card);
  stripes.bevel = 0.1f;
  stripes.texture = Warning;
  Draw(panel_, stripes);
  for (const auto& area : layout_.cards) {
    auto plate = Whole(area, 5.0f, theme_.card);
    plate.texture = [&, size = juce::Point<float>(plate.area.getWidth(), plate.area.getHeight()),
                     centre = plate.area.getCentre()](juce::Point<float> at) {
      return layout_.covered.toFloat().contains(at + centre) ? theme_.card
                                                             : Chipped(theme_.card, at, size);
    };
    DrawTall(panel_, plate, 3.0f, 0.7f);
    // Three, as the title has the other corner.
    const auto corners = plate.area.reduced(7.0f);
    for (const auto& at :
         {corners.getTopRight(), corners.getBottomLeft(), corners.getBottomRight()})
      DrawScrew(panel_, at);
  }
  if (layout_.window.isEmpty()) return {};
  auto behind = Canvas(layout_.editor.getWidth(), layout_.editor.getHeight());
  auto screen = Whole(layout_.window, 0.0f, theme_.card);
  screen.texture = [size = juce::Point<float>(screen.area.getWidth(), screen.area.getHeight())](
                       juce::Point<float> at) { return Phosphor(at, size); };
  Draw(behind, screen);
  return behind;
}

Backdrop::Page Backdrop::PageFor(const Layout& layout) {
  for (const auto& [drawn, page] : pages_)
    if (drawn == layout) return page;
  return pages_.emplace_back(layout, NewPage(layout)).second;
}

Backdrop::Page Backdrop::NewPage(const Layout& layout) const {
  Backdrop other(theme_, picture_);
  // Its edges can let a little through, and a page must not.
  const auto size = layout.editor * kScale;
  Page page{juce::Image(juce::Image::RGB, size.getWidth(), size.getHeight(), false), {}};
  juce::Graphics g(page.panel);
  g.fillAll(theme_.menu.withAlpha(1.0f));
  g.drawImageAt(other.Panel(layout), 0, 0);
  page.glass = other.Glass();
  return page;
}

void DrawFlat(juce::Graphics& g, const Theme& theme, const Backdrop::Layout& layout) {
  g.setColour(theme.panel);
  g.fillRect(layout.editor);
  g.setColour(theme.well);
  for (const auto& card : layout.cards) g.fillRoundedRectangle(card.toFloat(), 4.0f);
}

const juce::Image& Backdrop::Panel(const Layout& layout) {
  if (panel_.isValid() && layout_ == layout) return panel_;
  layout_ = layout;
  panel_ = Canvas(layout.editor.getWidth(), layout.editor.getHeight());
  if (theme_.flat) {
    juce::Graphics g(panel_);
    g.addTransform(juce::AffineTransform::scale(kScale));
    DrawFlat(g, theme_, layout);
    return panel_;
  }
  auto sky = picture_ == nullptr ? DrawMetal() : DrawGlass();
  glass_ = {};
  if (layout.window.isEmpty()) return panel_;
  const Block window{.area = layout.window.toFloat(), .corner = 2.0f * kGrid};
  const Block frame{.area = window.area.expanded(5.0f),
                    .corner = window.corner + 5.0f,
                    .bevel = 2.5f,
                    .face = theme_.card};
  DrawTall(panel_, frame, 2.0f, 0.4f);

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

void Panel::Place(juce::Graphics& g, const Backdrop::Layout& layout) {
  if (backdrop_.theme().flat) return DrawFlat(g, backdrop_.theme(), layout);
  if (std::exchange(wanted_, layout) != layout) startTimer(picture_.isNull() ? 1 : kSettlesMs);
  if (picture_.isNull()) {
    g.fillAll(backdrop_.theme().menu.withAlpha(1.0f));
    return g.fillAll(backdrop_.theme().card);
  }
  // What is covered, and what is on each side of it.
  const auto across = [](const Backdrop::Layout& of) {
    return std::array{0, of.covered.getX(), of.covered.getRight(), of.editor.getWidth()};
  };
  const auto down = [](const Backdrop::Layout& of) {
    return std::array{0, of.covered.getY(), of.covered.getBottom(), of.editor.getHeight()};
  };
  const auto from_x = across(drawn_), from_y = down(drawn_);
  const auto to_x = across(layout), to_y = down(layout);
  g.setOpacity(1.0f);
  for (size_t y = 0; y < 3; ++y)
    for (size_t x = 0; x < 3; ++x)
      g.drawImage(picture_, to_x[x], to_y[y], to_x[x + 1] - to_x[x], to_y[y + 1] - to_y[y],
                  from_x[x] * kScale, from_y[y] * kScale, (from_x[x + 1] - from_x[x]) * kScale,
                  (from_y[y + 1] - from_y[y]) * kScale);
}

void Panel::timerCallback() {
  constexpr int kLooksMs = 20;
  stopTimer();
  if (drawing_.valid()) {
    if (drawing_.wait_for(std::chrono::seconds(0)) == std::future_status::timeout)
      return startTimer(kLooksMs);
    auto picture = drawing_.get();
    if (being_drawn_ == wanted_) {
      picture_ = std::move(picture);
      drawn_ = wanted_;
      on_.repaint();
    }
  }
  if (drawn_ == wanted_) return;
  being_drawn_ = wanted_;
  try {
    drawing_ = start([this, layout = wanted_] { return backdrop_.NewPage(layout).panel; });
    startTimer(kLooksMs);
  } catch (const std::system_error&) {
    startTimer(kSettlesMs);  // To try again.
  }
}

}  // namespace audio::look
