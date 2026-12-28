#include "domains/media/libs/audio/ui/sheet.h"

#include <algorithm>

#include "domains/media/libs/audio/ui/about.h"

namespace audio {
namespace {

using look::kGrid;

constexpr int kWidest = 80 * kGrid;
constexpr int kOutside = 3 * kGrid;  // Room to click beside it.
constexpr int kInside = 2 * kGrid;
constexpr int kKeys = 5 * kGrid;

}  // namespace

Sheet::Sheet()
    : source_("sheet source", "Open the source code in a browser", Words("Source"),
              [] { juce::URL(kSource).launchInDefaultBrowser(); }),
      close_("sheet close", "Close", Words("Close"), [this] { Close(); }) {
  setComponentID("sheet");
  setWantsKeyboardFocus(true);
  title_.setComponentID("sheet title");
  title_.setFont(look::Type());
  title_.setBorderSize({});
  text_.setComponentID("sheet text");
  text_.setMultiLine(true);
  text_.setReadOnly(true);
  text_.setCaretVisible(false);
  text_.setPopupMenuEnabled(false);
  text_.setScrollbarsShown(true);
  text_.setFont(look::Type());
  text_.setBorder({});
  text_.setIndents(0, 0);
  for (auto* child : std::initializer_list<juce::Component*>{&title_, &text_, &source_, &close_})
    addAndMakeVisible(child);
}

void Sheet::Show(juce::Component& editor, const juce::String& title, const juce::String& text) {
  editor.addAndMakeVisible(this);
  setBounds(editor.getLocalBounds());
  toFront(true);
  setTitle(title);
  title_.setColour(juce::Label::textColourId, look::ThemeOf(*this).ink);
  title_.setText(title, juce::dontSendNotification);
  text_.setText(text, false);
  text_.moveCaretToTop(false);
  if (isShowing()) grabKeyboardFocus();
}

void Sheet::Close() {
  if (auto* const parent = getParentComponent()) parent->removeChildComponent(this);
}

juce::Rectangle<int> Sheet::Card() const {
  const int width = std::min(kWidest, getWidth() - 2 * kOutside);
  return {(getWidth() - width) / 2 / kGrid * kGrid, kOutside, width, getHeight() - 2 * kOutside};
}

bool Sheet::keyPressed(const juce::KeyPress& key) {
  if (key != juce::KeyPress::escapeKey) return false;
  Close();
  return true;
}

void Sheet::mouseDown(const juce::MouseEvent& event) {
  if (!Card().contains(event.getPosition())) Close();
}

void Sheet::resized() {
  auto area = Card().reduced(kInside);
  auto top = area.removeFromTop(kKeys);
  close_.setBounds(top.removeFromRight(8 * kGrid));
  source_.setBounds(top.removeFromRight(9 * kGrid));
  title_.setBounds(top);
  area.removeFromTop(kGrid);
  text_.setBounds(area);
}

void Sheet::paint(juce::Graphics& g) {
  g.fillAll(juce::Colours::black.withAlpha(0.5f));
  g.setColour(look::ThemeOf(*this).menu);
  g.fillRoundedRectangle(Card().toFloat(), static_cast<float>(kGrid));
}

}  // namespace audio
