#include "domains/media/apps/studio/footer.h"

#include <utility>

namespace studio {
namespace {

using audio::look::kGrid;

constexpr int kTurnOn = 10 * kGrid, kProgress = 30 * kGrid;

}  // namespace

Footer::Footer(Session& session)
    : session_(session),
      turn_on_("turn on", "Restart", audio::Words("Restart"), [this] { session_.TurnOn(); }) {
  setComponentID("footer");
  setFocusContainerType(FocusContainerType::focusContainer);
  addChildComponent(turn_on_);
}

void Footer::Refresh() {
  if (const auto status = session_.Status(); status != getTitle()) {
    setTitle(status);
    repaint();
  }
  turn_on_.setVisible(session_.off());
}

void Footer::ShowProgress(const juce::String& progress) {
  if (std::exchange(progress_, progress) == progress) return;
  setDescription(progress);
  repaint();
}

void Footer::paint(juce::Graphics& g) {
  g.setFont(audio::look::Type(audio::look::kSmall));
  g.setColour(audio::look::ThemeOf(*this).muted);
  auto area = getLocalBounds().withTrimmedRight(kTurnOn + kGrid);
  if (progress_.isNotEmpty())
    g.drawText(progress_, area.removeFromRight(kProgress), juce::Justification::centredRight, true);
  g.drawText(getTitle(), area, juce::Justification::centredLeft, true);
}

void Footer::resized() { turn_on_.setBounds(getLocalBounds().removeFromRight(kTurnOn)); }

}  // namespace studio
