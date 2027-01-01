#include "domains/media/libs/audio/ui/licenses.h"

#include <algorithm>
#include <functional>
#include <utility>

namespace audio {
namespace {

using look::kGrid;

constexpr int kList = 25 * kGrid;
constexpr int kRow = 3 * kGrid;

}  // namespace

class Licenses::Row final : public juce::Button {
 public:
  Row(const juce::String& name, std::function<void()> pick) : Button(name) {
    setComponentID("license " + name);
    setRadioGroupId(1);
    setClickingTogglesState(true);
    setWantsKeyboardFocus(false);  // The host's keys may be playing notes.
    onClick = std::move(pick);
  }

 private:
  void paintButton(juce::Graphics& g, bool highlighted, bool) override {
    const auto& theme = look::ThemeOf(*this);
    const auto area = getLocalBounds().toFloat();
    if (getToggleState()) {
      g.setColour(theme.blue.withAlpha(0.16f));
      g.fillRoundedRectangle(area, 6.0f);
      g.setColour(theme.blue);
      g.fillRoundedRectangle(area.withWidth(look::kStroke), 1.5f);
    }
    g.setFont(look::Type());
    g.setColour(getToggleState() || highlighted ? theme.ink : theme.muted);
    g.drawText(getName(), getLocalBounds().withTrimmedLeft(3 * kGrid / 2),
               juce::Justification::centredLeft, true);
  }
};

Licenses::Licenses(look::Backdrop& backdrop, Sketch mark, std::vector<Notice> notices)
    : Sheet(backdrop, 1.0), mark_(std::move(mark)), notices_(std::move(notices)) {
  setComponentID("licenses");
  setTitle("Licenses");
  for (const auto& notice : notices_) {
    rows_.push_back(std::make_unique<Row>(notice.name, [this, &notice] { Pick(notice); }));
    list_.addAndMakeVisible(*rows_.back());
  }
  terms_.setComponentID("license terms");
  view_.setComponentID("license list");
  view_.setViewedComponent(&list_, false);
  view_.setScrollBarsShown(true, false);
  view_.setScrollBarThickness(kGrid);
  view_.setWantsKeyboardFocus(false);
  addAndMakeVisible(view_);
  addAndMakeVisible(terms_);
  rows_.front()->setToggleState(true, juce::dontSendNotification);
  Pick(notices_.front());
}

Licenses::~Licenses() = default;

void Licenses::Pick(const Notice& notice) {
  terms_.Read(PassagesOf("# " + (notice.name + " " + notice.version).trim() + "\n" +
                         notice.license + "\n\n" + notice.text));
}

void Licenses::Arrange(juce::Rectangle<int> area, look::Backdrop::Layout& layout) {
  layout.window = area.removeFromTop(std::min(14 * kGrid, getHeight() / 5 / kGrid * kGrid));
  name_ = layout.window.withTrimmedLeft(layout.window.getHeight());
  area.removeFromTop(2 * kGrid);
  const auto list = area.removeFromLeft(kList);
  area.removeFromLeft(2 * kGrid);
  layout.cards = {list, area};
  view_.setBounds(list.reduced(kGrid, 2 * kGrid));
  terms_.setBounds(area.reduced(3 * kGrid, 2 * kGrid));
  const int width = view_.getWidth() - 2 * kGrid;
  list_.setSize(width, kRow * static_cast<int>(rows_.size()));
  auto rows = list_.getLocalBounds();
  for (const auto& row : rows_) row->setBounds(rows.removeFromTop(kRow));
}

void Licenses::DrawWords(juce::Graphics& g) {
  const auto& window = layout().window;
  g.setColour(look::ThemeOf(*this).ink);
  mark_(g, window.withWidth(window.getHeight()).reduced(2 * kGrid + kGrid / 2));
  DrawName(g, "Licenses", name_, 36.0f);
}

}  // namespace audio
