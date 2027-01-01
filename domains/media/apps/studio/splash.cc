#include "domains/media/apps/studio/splash.h"

#include <algorithm>
#include <utility>

#include "domains/media/apps/studio/about.h"
#include "domains/media/apps/studio/library.h"
#include "domains/media/libs/audio/app/icon.h"

namespace studio {
namespace {

namespace look = audio::look;
using look::kGrid;

constexpr char kGoOn[] = "Continue in Background";
constexpr int kIcon = 14 * kGrid, kBar = kGrid / 2;

}  // namespace

Splash::Splash(std::function<void()> on_go_on)
    : on_go_on_(std::move(on_go_on)),
      icon_(audio::IconOf(backdrop_, DrawMark, 2 * kIcon)),
      go_on_("go on", kGoOn, audio::Words(kGoOn), [this] { on_go_on_(); }) {
  setLookAndFeel(&look_);
  setName("Scanning Plug-ins");  // For the system, as it has no title.
  setOpaque(true);
  setWantsKeyboardFocus(true);
  addAndMakeVisible(go_on_);
  setSize(kWidth, kHeight);
  Show({});
}

Splash::~Splash() { setLookAndFeel(nullptr); }

void Splash::Show(const engine::Search& search) {
  // The last one that it began with, as the first may take long.
  const auto at = [](const auto& of) {
    return juce::File::createFileWithoutCheckingPath(of.at[of.at.size() - 1])
        .getFileNameWithoutExtension();
  };
  const bool same = search.done == search_.done && search.all == search_.all &&
                    at(search) == at(search_) && getTitle().isNotEmpty();
  search_ = search;
  if (same) return;
  setTitle(Progress(search));
  setDescription(search.all > 0 ? at(search) : juce::String());
  repaint();
}

void Splash::paint(juce::Graphics& g) {
  const auto& theme = backdrop_.theme();
  auto area = getLocalBounds().reduced(2 * kGrid);
  panel_.Place(g, {getLocalBounds(), {}, {area}, {}, 0, {}});
  area.reduce(3 * kGrid, 2 * kGrid);
  g.drawImage(icon_, area.removeFromTop(kIcon).toFloat(), juce::RectanglePlacement::centred);
  const auto line = [&](const juce::String& text, juce::Colour colour) {
    audio::DrawText(g, theme, text, colour, area.removeFromTop(3 * kGrid),
                    juce::Justification::centred);
  };
  g.setFont(look::Type());
  area.removeFromTop(kGrid);
  line("MuchQ Studio", theme.ink);
  line(juce::String("Version ") + STUDIO_VERSION, theme.muted);
  area.removeFromTop(kGrid);
  auto bar = area.removeFromTop(kBar).toFloat();
  g.setColour(theme.track);
  g.fillRoundedRectangle(bar, bar.getHeight() / 2);
  g.setColour(theme.blue);
  if (search_.all > 0)
    g.fillRoundedRectangle(bar.removeFromLeft(std::max(
                               bar.getHeight(), bar.getWidth() * static_cast<float>(search_.done) /
                                                    static_cast<float>(search_.all))),
                           bar.getHeight() / 2);
  area.removeFromTop(kGrid / 2);
  line(getTitle(), theme.ink);
  line(getDescription(), theme.muted);
}

void Splash::resized() {
  go_on_.setBounds(
      getLocalBounds().reduced(4 * kGrid).removeFromBottom(4 * kGrid).withSizeKeepingCentre(
          24 * kGrid, 4 * kGrid));
}

void Splash::userTriedToCloseWindow() {
  juce::JUCEApplicationBase::getInstance()->systemRequestedQuit();
}

bool Splash::keyPressed(const juce::KeyPress& key) {
  if (key != juce::KeyPress::escapeKey && key != juce::KeyPress::returnKey) return false;
  on_go_on_();
  return true;
}

}  // namespace studio
