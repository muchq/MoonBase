#include "domains/media/apps/studio/desk.h"

#include <algorithm>
#include <initializer_list>
#include <utility>

#include "domains/media/apps/studio/choices.h"
#include "domains/media/apps/studio/routes.h"

namespace studio {
namespace {

namespace look = audio::look;
using look::kGrid;

constexpr int kKeyHeight = 5 * kGrid;
constexpr int kFramesPerSecond = 30;

}  // namespace

Desk::Desk(Session& session, Transport& transport)
    : session_(session),
      transport_(transport),
      choose_("instrument", "Instrument", audio::Showing(instrument_),
              [this] {
                Instruments().showMenuAsync(
                    juce::PopupMenu::Options().withTargetComponent(choose_).withMinimumWidth(
                        choose_.getWidth()));
              }),
      edit_("editor", "Open Editor", audio::Words("Open Editor"),
            [this] { session_.ShowEditor(); }),
      route_("routes", "Output", audio::Showing(routes_),
             [this] {
               RoutesMenu(session_).showMenuAsync(
                   juce::PopupMenu::Options().withTargetComponent(route_));
             }),
      turn_on_("turn on", "Restart", audio::Words("Restart"), [this] { session_.TurnOn(); }),
      track_effects_(session, Effects::Of::kTrack),
      mix_effects_(session, Effects::Of::kMix),
      bar_(session, transport),
      arrangement_(session, transport),
      keys_(held_, backdrop_, [this] { on_settings(); }, "Settings") {
  setLookAndFeel(&look_);
  for (juce::Component* const each : std::initializer_list<juce::Component*>{
           &choose_, &edit_, &route_, &turn_on_, &track_effects_, &mix_effects_, &bar_,
           &arrangement_, &keys_})
    addAndMakeVisible(*each);
  tips_.setComponentID("tips");
  held_.addListener(this);
  session_.engine().on_keys = [this](const juce::String& held) { HoldElsewhere(held); };
  setSize(kWidth, kTop + kSong + audio::Keys::kHeight);
  Refresh();
  startTimerHz(kFramesPerSecond);
}

Desk::~Desk() {
  session_.engine().on_keys = [](const juce::String&) {};
  held_.removeListener(this);
  setLookAndFeel(nullptr);
}

void Desk::Refresh() {
  const auto* const instrument = session_.instrument();
  instrument_ = session_.on_bus() ? "Bus" : instrument ? instrument->name : "No Instrument";
  choose_.setEnabled(!session_.on_bus());
  routes_ = RoutesOf(session_);
  route_.setEnabled(routes_.isNotEmpty());
  route_.setTitle(routes_.isEmpty() ? "Output" : routes_);
  status_ = session_.Status();
  if (status_.isEmpty()) {
    const auto& playing = session_.engine().devices().playing;
    status_ = playing.isEmpty() ? "No audio output" : "Output: " + playing;
  }
  edit_.setEnabled(session_.playing());
  turn_on_.setVisible(session_.off());
  track_effects_.Refresh();
  mix_effects_.Refresh();
  bar_.Refresh();
  arrangement_.Refresh();
  // Not all of it, as each note that is recorded comes here.
  choose_.repaint();
  route_.repaint();
  repaint(words_);
}

juce::PopupMenu Desk::Instruments() {
  juce::PopupMenu menu;
  const auto* const now = session_.instrument();
  const auto add = [&](const juce::Array<juce::PluginDescription>& plugins) {
    AddPlugins(
        menu, plugins,
        [&](const auto& plugin) { return now && now->SameAs(project::Describe(plugin)); },
        [this](const auto& plugin) { session_.SetInstrument(plugin); });
  };
  add(session_.Instruments());
  if (const auto* const track = project::Find(session_.song(), session_.track());
      track && track->mover) {
    menu.addSeparator();
    add(session_.Others());
  }
  if (menu.getNumItems() == 0) menu.addItem(session_.NoInstruments(), false, false, nullptr);
  return menu;
}

void Desk::Tick() {
  if (juce::Component::getCurrentlyModalComponent() != nullptr) keys_.LetGo();
  bar_.Tick();
  const float last = level();
  arrangement_.Tick();
  if (level() != last) repaint(gauge_);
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
  const auto& theme = backdrop_.theme();
  panel_.Place(g, {getLocalBounds(), {}, {card_, song_}, {}, 0, arrangement_.getBounds()});
  g.setFont(look::Type());
  audio::DrawText(g, theme, status_, theme.ink, words_, juce::Justification::centredLeft);
  g.setColour(theme.track);
  g.fillRoundedRectangle(gauge_.toFloat(), 3.0f);
  g.setColour(level() >= 1.0f ? theme.caps[0] : theme.blue);
  g.fillRoundedRectangle(
      gauge_.toFloat().withWidth(static_cast<float>(gauge_.getWidth()) * level()), 3.0f);
}

void Desk::resized() {
  auto area = getLocalBounds();
  keys_.setBounds(area.removeFromBottom(audio::Keys::kHeight));
  song_ = area.withTrimmedTop(kTop).reduced(2 * kGrid, kGrid);
  area = area.withHeight(kTop);
  auto song = song_.reduced(2 * kGrid, kGrid);
  bar_.setBounds(song.removeFromTop(kKeyHeight));
  song.removeFromTop(kGrid);
  arrangement_.setBounds(song);
  card_ = area.reduced(2 * kGrid).withTrimmedBottom(-kGrid);
  auto inside = card_.reduced(2 * kGrid, kGrid);
  gauge_ = inside.removeFromBottom(kGrid);
  inside = inside.withSizeKeepingCentre(inside.getWidth(), 2 * kKeyHeight + kGrid);
  auto row = inside.removeFromTop(kKeyHeight);
  auto effects = inside.removeFromBottom(kKeyHeight);
  track_effects_.setBounds(effects.removeFromLeft(effects.getWidth() / 2).withTrimmedRight(kGrid));
  mix_effects_.setBounds(effects.withTrimmedLeft(kGrid));
  choose_.setBounds(row.removeFromLeft(24 * kGrid));
  row.removeFromLeft(kGrid);
  edit_.setBounds(row.removeFromLeft(14 * kGrid));
  row.removeFromLeft(kGrid);
  route_.setBounds(row.removeFromLeft(20 * kGrid));
  row.removeFromLeft(2 * kGrid);
  turn_on_.setBounds(row.removeFromRight(12 * kGrid));
  words_ = row;
}

}  // namespace studio
