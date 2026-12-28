#include "domains/media/libs/audio/ui/sheet.h"

#include <algorithm>

#include "domains/media/libs/audio/ui/preset_bar.h"

namespace audio {
namespace {

using look::kGrid;

constexpr int kMargin = 2 * kGrid;
constexpr int kTop = kGrid + PresetBar::kHeight + kGrid;

}  // namespace

Sheet::Sheet(const look::Backdrop& backdrop, double clear)
    : backdrop_(backdrop),
      clear_(clear),
      close_(
          "sheet close", "Back",
          [](juce::Graphics& g, juce::Rectangle<int> area) {
            look::DrawChevron(g, area.removeFromLeft(4 * kGrid).toFloat().getCentre(), 0.25f);
            Words("Back")(g, area.withTrimmedRight(3 * kGrid / 2));
          },
          [this] { Close(); }) {
  setOpaque(true);  // So that nothing under it is drawn.
  setWantsKeyboardFocus(true);
  addAndMakeVisible(close_);
}

void Sheet::Show(juce::Component& editor) {
  editor.addAndMakeVisible(this);
  if (on_open) on_open(true);
  if (getBounds() == editor.getLocalBounds()) {
    resized();
  } else {
    setBounds(editor.getLocalBounds());
  }
  toFront(true);
  if (isShowing()) grabKeyboardFocus();
}

void Sheet::Close() {
  if (auto* const parent = getParentComponent()) parent->removeChildComponent(this);
  // Tens of megabytes, which nobody is looking at.
  behind_ = veil_ = picture_ = {};
  if (on_open) on_open(false);
}

bool Sheet::keyPressed(const juce::KeyPress& key) {
  if (key != juce::KeyPress::escapeKey) return false;
  Close();
  return true;
}

void Sheet::mouseDown(const juce::MouseEvent& event) {
  const auto holds = [&](const juce::Rectangle<int>& area) {
    return area.contains(event.getPosition());
  };
  if (!holds(layout_.window) && std::ranges::none_of(layout_.cards, holds)) Close();
}

void Sheet::resized() {
  close_.setBounds(kMargin, kGrid, 11 * kGrid, PresetBar::kHeight);
  look::Backdrop::Layout layout{getLocalBounds(), {}, {}, close_.getBounds()};
  Arrange(getLocalBounds().withTrimmedTop(kTop).reduced(kMargin, 0).withTrimmedBottom(kMargin),
          layout);
  layout_ = std::move(layout);  // Only now, as Arrange waits for whatever still reads it.
  // It depends on nothing else, so opening again needs no other.
  if (panel_for_ != getLocalBounds()) {
    // A copy, as one that draws keeps what it drew.
    auto backdrop = backdrop_;
    // A backdrop's edges can let a little through, and a sheet must not.
    panel_ =
        juce::Image(juce::Image::RGB, getWidth() * look::kScale, getHeight() * look::kScale, false);
    juce::Graphics g(panel_);
    g.fillAll(backdrop.theme().menu.withAlpha(1.0f));
    g.drawImageAt(backdrop.Panel(layout_), 0, 0);
    glass_ = backdrop.Glass();
  }
  panel_for_ = getLocalBounds();
  DrawEnds();
  Hang(Compose([](auto&, auto) {}));
}

void Sheet::DrawEnds() {
  const auto& window = layout_.window;
  const auto area = window.withZeroOrigin();
  // Opaque, which is quicker to put on the screen.
  behind_ = juce::Image(juce::Image::RGB, window.getWidth() * look::kScale,
                        window.getHeight() * look::kScale, true);
  veil_ = look::Canvas(window.getWidth(), window.getHeight());
  const auto scale = juce::AffineTransform::scale(look::kScale);
  {
    juce::Graphics g(behind_);
    g.addTransform(scale);
    look::Place(g, panel_, layout_.editor - window.getPosition());
  }
  {
    juce::Graphics g(veil_);
    g.addTransform(scale);
    DrawMist(g, area.toFloat());
    look::Place(g, glass_, area);
  }

  veiled_.clear();
  {
    constexpr int kTile = 32;
    const juce::Image::BitmapData pixels(veil_, juce::Image::BitmapData::readOnly);
    for (int top = 0; top < pixels.height; top += kTile) {
      for (int left = 0; left < pixels.width; left += kTile) {
        const auto tile =
            juce::Rectangle(left, top, kTile, kTile).getIntersection(veil_.getBounds());
        const auto shows = [&] {
          for (int y = tile.getY(); y < tile.getBottom(); ++y)
            for (int x = tile.getX(); x < tile.getRight(); ++x)
              if (pixels.getPixelColour(x, y).getAlpha() > 0) return true;
          return false;
        };
        if (shows()) veiled_.addWithoutMerging(tile);
      }
    }
  }
  veiled_.consolidate();
  veil_ = look::ForScreen(std::move(veil_));
}

juce::Image Sheet::Compose(
    const std::function<void(juce::Graphics&, juce::Rectangle<float>)>& draw) const {
  auto picture = behind_.createCopy();
  juce::Graphics g(picture);
  {
    const juce::Graphics::ScopedSaveState state(g);
    g.addTransform(juce::AffineTransform::scale(look::kScale));
    draw(g, layout_.window.withZeroOrigin().toFloat());
  }
  g.reduceClipRegion(veiled_);
  g.setOpacity(1.0f);
  g.drawImageAt(veil_, 0, 0);
  return picture;
}

void Sheet::DrawMist(juce::Graphics& g, juce::Rectangle<float> window) const {
  const auto& theme = backdrop_.theme();
  // Over a screen rather than glass, it is only dark.
  const auto colour = theme.panel.isTransparent() ? theme.edge : theme.menu;
  juce::ColourGradient mist(colour.withAlpha(0.88f), window.getTopLeft(), colour.withAlpha(0.0f),
                            window.getTopRight(), false);
  constexpr int kSteps = 12;  // Eased, so that neither end shows.
  for (int i = 0; i < kSteps; ++i) {
    const float t = static_cast<float>(i) / (kSteps - 1);
    mist.addColour(clear_ * (0.5 + 0.5 * t),
                   colour.withAlpha(0.88f * (1.0f - t * t * (3.0f - 2.0f * t))));
  }
  g.setGradientFill(mist);
  g.fillRect(window);
}

void Sheet::DrawName(juce::Graphics& g, const juce::String& text, juce::Rectangle<int> area,
                     float size) const {
  g.setColour(look::ThemeOf(*this).ink);
  g.setFont(look::Type().withPointHeight(size));
  g.drawText(text, area, juce::Justification::centredLeft, false);
}

void Sheet::paint(juce::Graphics& g) {
  if (!layout_.window.contains(g.getClipBounds())) look::Place(g, panel_, getLocalBounds());
  look::Place(g, picture_, layout_.window);
  DrawWords(g);
  const auto& theme = look::ThemeOf(*this);
  if (theme.glow.isTransparent()) return;
  for (const auto* child : getChildren()) {
    if (dynamic_cast<const Key*>(child) == nullptr) continue;
    const auto top = look::KeyTop(child->getBounds());
    look::Place(g, parts_->Glow(top.getWidth(), top.getHeight(), 6.0f, theme.glow),
                top.expanded(look::kSpill));
  }
}

}  // namespace audio
