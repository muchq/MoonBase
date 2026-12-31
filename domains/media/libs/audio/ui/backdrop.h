#ifndef DOMAINS_MEDIA_LIBS_AUDIO_UI_BACKDROP_H
#define DOMAINS_MEDIA_LIBS_AUDIO_UI_BACKDROP_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <utility>
#include <vector>

#include "domains/media/libs/audio/ui/look.h"

namespace audio::look {

// The panel of an editor: frosted glass over a picture, which shows clear in the
// window. Or with no picture, painted plates on rust, and a scope in the window. Drawn once, at the
// resolution of a Retina screen, since shading it for every frame would be slow. Share it between
// editors.
class Backdrop {
 public:
  // `picture` is upright, for a phone, and gets laid on its side. It is only
  // loaded to draw with.
  Backdrop(const Theme& theme, std::function<juce::Image()> picture = nullptr)
      : theme_(theme), picture_(std::move(picture)) {}

  const Theme& theme() const { return theme_; }

  struct Layout {
    juce::Rectangle<int> editor;
    juce::Rectangle<int> window;
    std::vector<juce::Rectangle<int>> cards;
    juce::Rectangle<int> bar;  // The name and the presets, over the window.
    int tallest = 0;  // If the editor can grow, so that its sky or its rust stays where it is.
    bool operator==(const Layout&) const = default;
  };
  const juce::Image& Panel(const Layout& layout);

  // The glass in the window of the last panel, to draw over what is behind it.
  const juce::Image& Glass() const { return glass_; }

  // For a page that covers an editor. Kept, one for each layout, beside the editor's own.
  struct Page {
    juce::Image panel;  // Opaque.
    juce::Image glass;
  };
  Page PageFor(const Layout& layout);
  // One that isn't.
  Page Draw(const Layout& layout) const;

  bool pictured() const { return picture_ != nullptr; }

 private:
  // Each draws the panel up to its cards, and returns what is behind the window.
  juce::Image DrawGlass();
  juce::Image DrawMetal();

  const Theme& theme_;
  const std::function<juce::Image()> picture_;
  Layout layout_;
  juce::Image panel_;
  juce::Image glass_;
  std::vector<std::pair<Layout, Page>> pages_;
};

// The page of something that can change its size. As drawing one is slow, the last is stretched
// until the size has stayed as it is for a moment. Only that one is kept.
class Panel final : private juce::Timer {
 public:
  static constexpr int kSettlesMs = 150;

  // Both must outlive this. `on` is repainted once there is a new one.
  Panel(const Backdrop& backdrop, juce::Component& on) : backdrop_(backdrop), on_(on) {}

  const juce::Image& For(const Backdrop::Layout& layout);
  void Tick();  // Now and then, by itself, from when that changes until it has settled.

  std::function<juce::uint32()> now = &juce::Time::getMillisecondCounter;

 private:
  void timerCallback() override { Tick(); }

  const Backdrop& backdrop_;
  juce::Component& on_;
  Backdrop::Layout drawn_, wanted_;
  juce::uint32 changed_ = 0;  // When the second did.
  juce::Image picture_;
};

}  // namespace audio::look

#endif
