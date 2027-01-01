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
      devices_(session),
      keys_(held_, backdrop_, [this] { on_settings(); }, "Settings") {
  setLookAndFeel(&look_);
  for (juce::Component* const each :
       std::initializer_list<juce::Component*>{&bar_, &arrangement_, &devices_, &keys_})
    addAndMakeVisible(*each);
  bar_.on_settings = [this] { on_settings(); };
  bar_.on_types = [this](bool on) {
    keys_.Type(on);
    on_types(on);
  };
  tips_.setComponentID("tips");
  held_.addListener(this);
  session_.engine().on_keys = [this](const juce::String& held) { HoldElsewhere(held); };
  setSize(kWidth, kTop + kSong + kDevices + audio::Keys::kHeight);
  Refresh();
  startTimerHz(kFramesPerSecond);
}

Desk::~Desk() {
  session_.engine().on_keys = [](const juce::String&) {};
  held_.removeListener(this);
  setLookAndFeel(nullptr);
}

void Desk::Refresh() {
  bar_.Refresh();
  arrangement_.Refresh();
  devices_.Refresh();
}

void Desk::SetTypes(bool on) {
  bar_.SetTypes(on);
  keys_.Type(on);
}

void Desk::Tick() {
  if (juce::Component::getCurrentlyModalComponent() != nullptr) keys_.LetGo();
  bar_.Tick();
  arrangement_.Tick();
  bar_.ShowLevel(level());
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

void Desk::paint(juce::Graphics& g) {
  panel_.Place(g, {getLocalBounds(), {}, {top_, song_, card_}, {}, 0, arrangement_.getBounds()});
}

void Desk::resized() {
  auto area = getLocalBounds();
  const auto inside = [](juce::Rectangle<int> card) { return card.reduced(2 * kGrid, kGrid); };
  keys_.setBounds(area.removeFromBottom(audio::Keys::kHeight));
  top_ = area.removeFromTop(kTop).reduced(2 * kGrid).withTrimmedBottom(-kGrid);
  card_ = inside(area.removeFromBottom(kDevices));
  song_ = inside(area);
  bar_.setBounds(inside(top_));
  arrangement_.setBounds(inside(song_));
  devices_.setBounds(inside(card_));
}

}  // namespace studio
