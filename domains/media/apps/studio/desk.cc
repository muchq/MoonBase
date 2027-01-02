#include "domains/media/apps/studio/desk.h"

#include <algorithm>
#include <initializer_list>
#include <utility>

namespace studio {
namespace {

namespace look = audio::look;
using look::kGrid;

constexpr int kFramesPerSecond = 30;

}  // namespace

Desk::Desk(Session& session, Transport& transport)
    : session_(session),
      transport_(transport),
      bar_(session, transport),
      arrangement_(session, transport),
      footer_(session),
      keys_(held_, backdrop_, [] {}, "") {
  setLookAndFeel(&look_);
  for (juce::Component* const each :
       std::initializer_list<juce::Component*>{&bar_, &arrangement_, &footer_, &keys_})
    addAndMakeVisible(*each);
  bar_.on_settings = [this] { on_settings(); };
  bar_.on_types = [this](bool on) {
    keys_.Type(on);
    on_types(on);
  };
  tips_.setComponentID("tips");
  held_.addListener(this);
  arrangement_.roll().addComponentListener(this);
  PlacePiano();
  session_.engine().on_keys = [this](const juce::String& held) { HoldElsewhere(held); };
  setSize(kWidth, kTop + kSong + kKeys);
  Refresh();
  startTimerHz(kFramesPerSecond);
}

Desk::~Desk() {
  session_.engine().on_keys = [](const juce::String&) {};
  arrangement_.roll().removeComponentListener(this);
  held_.removeListener(this);
  setLookAndFeel(nullptr);
}

void Desk::Refresh() {
  bar_.Refresh();
  arrangement_.Refresh();
  footer_.Refresh();
}

void Desk::SetTypes(bool on) {
  bar_.SetTypes(on);
  keys_.Type(on);
}

void Desk::ShowPiano(bool on) {
  if (std::exchange(piano_, on) == on) return;
  PlacePiano();
  on_piano(on);
}

void Desk::PlacePiano() {
  keys_.setVisible(piano_ && !arrangement_.roll().isVisible());
  resized();
}

void Desk::Tick() {
  if (juce::Component::getCurrentlyModalComponent() != nullptr) keys_.LetGo();
  bar_.Tick();
  arrangement_.Tick();
}

void Desk::HoldElsewhere(const juce::String& held) {
  const bool space = held.containsChar(' ') && !elsewhere_.containsChar(' ');
  elsewhere_ = held;
  if (juce::Component::getCurrentlyModalComponent() != nullptr) return keys_.LetGo();
  // Only those, as nobody tells the desk that one came up there.
  const auto here = std::exchange(keys_.is_down, [&](const juce::KeyPress& key) {
    return held.containsChar(static_cast<char>(key.getKeyCode()));
  });
  keys_.keyStateChanged(held.isNotEmpty(), nullptr);
  keys_.is_down = here;
  if (space) transport_.Toggle();
}

void Desk::handleNoteOn(juce::MidiKeyboardState*, int channel, int note, float velocity) {
  session_.Play(juce::MidiMessage::noteOn(channel, note, velocity));
}

void Desk::handleNoteOff(juce::MidiKeyboardState*, int channel, int note, float velocity) {
  session_.Play(juce::MidiMessage::noteOff(channel, note, velocity));
}

void Desk::paint(juce::Graphics& g) { g.fillAll(theme().panel); }

void Desk::resized() {
  auto area = getLocalBounds();
  footer_.setBounds(area.removeFromBottom(Footer::kHeight).reduced(kGrid, 0));
  if (keys_.isVisible()) keys_.setBounds(area.removeFromBottom(kKeys));
  bar_.setBounds(area.removeFromTop(kTop).reduced(kGrid));
  arrangement_.setBounds(area);
}

}  // namespace studio
