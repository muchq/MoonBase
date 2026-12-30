#ifndef DOMAINS_MEDIA_LIBS_AUDIO_UI_SHEET_H
#define DOMAINS_MEDIA_LIBS_AUDIO_UI_SHEET_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <utility>

#include "domains/media/libs/audio/ui/backdrop.h"
#include "domains/media/libs/audio/ui/controls.h"

namespace audio {

// Another side of an editor, over all of it and in the same material. Escape, Back or a click
// outside the window and the cards turns it round again.
class Sheet : public juce::Component {
 public:
  // Mist covers the left of the window, for words, and is gone by `clear` of the way across.
  Sheet(look::Backdrop& backdrop, double clear);

  // Covers `editor` until it is closed.
  void Show(juce::Component& editor);
  void Close();
  std::function<void(bool open)> on_open;  // Told of both.

  const look::Backdrop::Layout& layout() const { return layout_; }

  bool keyPressed(const juce::KeyPress& key) final;
  void mouseDown(const juce::MouseEvent& event) override;
  void resized() final;
  // An editor can grow and shrink under it.
  void parentSizeChanged() final { setBounds(getParentComponent()->getLocalBounds()); }
  void paint(juce::Graphics& g) final;

 protected:
  // Puts everything in the area under Back. The window and the cards of `layout` go there too.
  virtual void Arrange(juce::Rectangle<int> area, look::Backdrop::Layout& layout) = 0;
  // Over the window.
  virtual void DrawWords(juce::Graphics& g) = 0;

  // The window with something in it, behind the mist and the glass. Any thread can do this
  // between one call of Arrange and the next.
  juce::Image Compose(
      const std::function<void(juce::Graphics&, juce::Rectangle<float>)>& draw) const;
  // What the window shows. Arranging empties it.
  void Hang(juce::Image picture) { picture_ = std::move(picture); }

  void DrawName(juce::Graphics& g, const juce::String& text, juce::Rectangle<int> area,
                float size) const;

 private:
  void DrawMist(juce::Graphics& g, juce::Rectangle<float> window) const;
  // Draws the two pictures that everything in the window goes between.
  void DrawEnds();

  look::Backdrop& backdrop_;
  const double clear_;
  look::Backdrop::Layout layout_;
  look::Backdrop::Page page_;
  juce::Image behind_;               // What the panel has in the window.
  juce::Image veil_;                 // The mist and the glass over it.
  juce::RectangleList<int> veiled_;  // Where that has anything, in its pixels.
  juce::Image picture_;
  juce::SharedResourcePointer<look::Parts> parts_;
  Key close_;
};

}  // namespace audio

#endif
