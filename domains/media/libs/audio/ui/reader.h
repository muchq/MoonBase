#ifndef DOMAINS_MEDIA_LIBS_AUDIO_UI_READER_H
#define DOMAINS_MEDIA_LIBS_AUDIO_UI_READER_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <utility>
#include <vector>

namespace audio {

// A heading, an item of a list, or a paragraph.
struct Passage {
  enum class Kind { kHeading, kItem, kText };

  Kind kind;
  juce::String text;
  bool apart;  // From the one before.
  bool operator==(const Passage&) const = default;
};
// Enough of Markdown for a changelog, and for license files, which are often wrapped at 80
// columns: those lines are joined again, to fit any width. No word is lost.
std::vector<Passage> PassagesOf(const juce::String& text);

// Text to scroll through.
class Reader final : public juce::Component {
 public:
  Reader();
  // In place of the theme's muted one.
  explicit Reader(juce::Colour colour) : Reader() { page_.colour = colour; }

  // From the top.
  void Read(std::vector<Passage> passages);
  const std::vector<Passage>& passages() const { return page_.passages; }

  void resized() override;
  std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

 private:
  struct Page final : juce::Component {
    void LayOut(int width);
    void paint(juce::Graphics& g) override;

    juce::Colour colour;
    std::vector<Passage> passages;
    std::vector<std::pair<juce::Rectangle<int>, juce::TextLayout>> laid_out;
  };

  void LayOut();

  Page page_;
  juce::Viewport view_;
};

}  // namespace audio

#endif
