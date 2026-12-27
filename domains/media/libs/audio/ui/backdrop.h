#ifndef DOMAINS_MEDIA_LIBS_AUDIO_UI_BACKDROP_H
#define DOMAINS_MEDIA_LIBS_AUDIO_UI_BACKDROP_H

#include <juce_graphics/juce_graphics.h>

#include <functional>
#include <utility>
#include <vector>

namespace audio::look {

// The panel of an editor: frosted glass over a picture, which shows clear in the
// window. Drawn once, at the resolution of a Retina screen, since shading it for
// every frame would be slow. Share it between editors.
class Backdrop {
 public:
  // `picture` is upright, for a phone, and gets laid on its side. It is only
  // loaded to draw with.
  explicit Backdrop(std::function<juce::Image()> picture) : picture_(std::move(picture)) {}

  struct Layout {
    juce::Rectangle<int> editor;
    juce::Rectangle<int> window;
    std::vector<juce::Rectangle<int>> cards;
    bool operator==(const Layout&) const = default;
  };
  const juce::Image& Panel(const Layout& layout);

  // The glass in the window of the last panel, to draw over what is behind it.
  const juce::Image& Glass() const { return glass_; }

 private:
  const std::function<juce::Image()> picture_;
  Layout layout_;
  juce::Image panel_;
  juce::Image glass_;
};

}  // namespace audio::look

#endif
