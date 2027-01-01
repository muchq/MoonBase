#include "domains/media/apps/studio/footer.h"

namespace studio {
namespace {

using audio::look::kGrid;

constexpr int kTurnOn = 10 * kGrid;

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

void Footer::paint(juce::Graphics& g) {
  g.setFont(audio::look::Type());
  g.setColour(audio::look::ThemeOf(*this).muted);
  g.drawText(getTitle(), getLocalBounds().withTrimmedRight(kTurnOn + kGrid),
             juce::Justification::centredLeft, true);
}

void Footer::resized() { turn_on_.setBounds(getLocalBounds().removeFromRight(kTurnOn)); }

}  // namespace studio
