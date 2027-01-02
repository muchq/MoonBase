#include "domains/media/libs/audio/ui/reader.h"

#include <algorithm>
#include <cmath>
#include <memory>

#include "domains/media/libs/audio/ui/look.h"

namespace audio {
namespace {

using look::kGrid;

constexpr int kWidest = 88 * kGrid;  // Longer lines are hard to follow.
constexpr int kIndent = 2 * kGrid;
constexpr int kWrapped = 45;  // No shorter line was broken to fit.

}  // namespace

std::vector<Passage> PassagesOf(const juce::String& text) {
  using Kind = Passage::Kind;
  std::vector<Passage> passages;
  bool apart = false, wrapped = false;
  int last_indent = 0;
  for (const auto& whole : juce::StringArray::fromLines(text)) {
    const auto line = whole.trim();
    if (line.isEmpty()) {
      apart = !passages.empty();
      wrapped = false;
      continue;
    }
    const int indent = whole.length() - whole.trimStart().length();
    // Under the words of "1." or "(a)", or where the last line was.
    const auto hangs = [&] {
      const auto& last = passages.back();
      return last.kind == Kind::kItem || indent == last_indent ||
             (indent > last_indent && last.text.upToFirstOccurrenceOf(" ", false, false)
                                          .containsOnly("()0123456789abcdefghijkl."));
    };
    if (line.startsWithChar('#') && line.trimCharactersAtStart("#").startsWithChar(' ')) {
      passages.push_back({Kind::kHeading, line.trimCharactersAtStart("# "), apart});
      wrapped = false;
    } else if (line.startsWith("- ") || line.startsWith("* ")) {
      passages.push_back({Kind::kItem, line.substring(2).trim(), apart});
      wrapped = true;
    } else if (wrapped && !line.startsWith("Copyright") && (indent == 0 || hangs())) {
      passages.back().text << " " << line;
    } else {
      passages.push_back({Kind::kText, line, apart});
      wrapped = true;
    }
    wrapped = wrapped && line.length() >= kWrapped;
    apart = false;
    last_indent = indent;
  }
  for (auto& each : passages)  // As there is only one weight.
    if (each.kind == Kind::kItem) each.text = each.text.replace("**", "");
  return passages;
}

Reader::Reader() {
  view_.setViewedComponent(&page_, false);
  view_.setScrollBarsShown(true, false);
  view_.setScrollBarThickness(kGrid);
  view_.setWantsKeyboardFocus(false);  // The host's keys may be playing notes.
  addAndMakeVisible(view_);
}

void Reader::Read(std::vector<Passage> passages) {
  juce::StringArray all;
  for (const auto& passage : passages) all.add(passage.text);
  setTitle(all.joinIntoString("\n"));
  page_.passages = std::move(passages);
  LayOut();
  view_.setViewPosition(0, 0);
  page_.repaint();
}

void Reader::resized() {
  view_.setBounds(getLocalBounds());
  LayOut();
}

void Reader::LayOut() {
  // Before that it has no editor to take its colours from.
  if (getWidth() > 0) page_.LayOut(getWidth() - 2 * kGrid);
}

std::unique_ptr<juce::AccessibilityHandler> Reader::createAccessibilityHandler() {
  return std::make_unique<juce::AccessibilityHandler>(*this, juce::AccessibilityRole::staticText);
}

void Reader::Page::LayOut(int width) {
  const auto& theme = look::ThemeOf(*this);
  const auto font = look::Type();
  laid_out.clear();
  int y = 0;
  for (const auto& passage : passages) {
    const bool item = passage.kind == Passage::Kind::kItem;
    const int left = item ? kIndent : 0;
    juce::AttributedString text;
    text.append(passage.text, font,
                passage.kind == Passage::Kind::kHeading ? theme.ink
                : colour.isTransparent()                ? theme.muted
                                                        : colour);
    text.setLineSpacing(3.0f);
    juce::TextLayout layout;
    layout.createLayout(text, static_cast<float>(std::min(kWidest, width) - left));
    if (passage.apart) y += passage.kind == Passage::Kind::kHeading ? 2 * kGrid : kGrid;
    const int height = static_cast<int>(std::ceil(layout.getHeight()));
    laid_out.emplace_back(juce::Rectangle(left, y, width - left, height), std::move(layout));
    y += height + kGrid / 2;
  }
  setSize(width, y);
}

void Reader::Page::paint(juce::Graphics& g) {
  const auto& theme = look::ThemeOf(*this);
  const auto shown = g.getClipBounds();
  for (size_t i = 0; i < laid_out.size(); ++i) {
    const auto& [area, layout] = laid_out[i];
    if (!area.intersects(shown.withX(0).withWidth(getWidth()))) continue;
    layout.draw(g, area.toFloat());
    if (passages[i].kind != Passage::Kind::kItem) continue;
    g.setColour(theme.blue);
    g.fillEllipse(juce::Rectangle(5.0f, 5.0f)
                      .withCentre({kGrid / 2.0f, static_cast<float>(area.getY()) + kGrid}));
  }
}

}  // namespace audio
