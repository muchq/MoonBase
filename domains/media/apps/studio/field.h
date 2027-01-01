#ifndef DOMAINS_MEDIA_APPS_STUDIO_FIELD_H
#define DOMAINS_MEDIA_APPS_STUDIO_FIELD_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <algorithm>

namespace studio {

// Has the text that is typed in a label be where the label shows it.
inline void Settle(juce::TextEditor& editor, const juce::Label& label) {
  const auto border = label.getBorderSize();
  constexpr int kCaret = 2;  // Which has room after the text.
  editor.setBorder({0, 0, 0, std::max(0, border.getRight() - kCaret)});
  editor.setIndents(border.getLeft(), 0);
  editor.setJustification(label.getJustificationType());
}

}  // namespace studio

#endif
