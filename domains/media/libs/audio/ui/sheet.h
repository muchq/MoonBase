#ifndef DOMAINS_MEDIA_LIBS_AUDIO_UI_SHEET_H
#define DOMAINS_MEDIA_LIBS_AUDIO_UI_SHEET_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>

#include "domains/media/libs/audio/ui/controls.h"

namespace audio {

// Something to read on a card over the whole editor. Escape, a click beside the
// card or its Close key puts it away.
class Sheet final : public juce::Component {
 public:
  Sheet();

  // Covers `editor` until it is closed.
  void Show(juce::Component& editor, const juce::String& title, const juce::String& text);
  void Close();

  juce::Rectangle<int> Card() const;

  bool keyPressed(const juce::KeyPress& key) override;
  void mouseDown(const juce::MouseEvent& event) override;
  void resized() override;
  void paint(juce::Graphics& g) override;

 private:
  juce::Label title_;
  juce::TextEditor text_;
  Key source_, close_;
};

}  // namespace audio

#endif
