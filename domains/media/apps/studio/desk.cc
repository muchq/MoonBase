#include "domains/media/apps/studio/desk.h"

#include <algorithm>
#include <initializer_list>
#include <utility>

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
      choose_("instrument", "Instrument", audio::Showing(instrument_),
              [this] {
                Instruments().showMenuAsync(
                    juce::PopupMenu::Options().withTargetComponent(choose_).withMinimumWidth(
                        choose_.getWidth()));
              }),
      edit_("editor", "Open editor", audio::Words("Open editor"),
            [this] { session_.ShowEditor(); }),
      route_("routes", "Goes to", audio::Showing(routes_),
             [this] {
               RoutesMenu(session_).showMenuAsync(
                   juce::PopupMenu::Options().withTargetComponent(route_));
             }),
      turn_on_("turn on", "Turn on", audio::Words("Turn on"), [this] { session_.TurnOn(); }),
      track_effects_(session, Effects::Of::kTrack),
      mix_effects_(session, Effects::Of::kMix),
      bar_(session, transport),
      arrangement_(session, transport),
      keys_(held_, backdrop_, [this] {
        SoundMenu(session_.engine())
            .showMenuAsync(juce::PopupMenu::Options().withTargetComponent(
                keys_.findChildWithID("app settings")));
      }) {
  setLookAndFeel(&look_);
  for (juce::Component* const each : std::initializer_list<juce::Component*>{
           &choose_, &edit_, &route_, &turn_on_, &track_effects_, &mix_effects_, &bar_,
           &arrangement_, &keys_})
    addAndMakeVisible(*each);
  held_.addListener(this);
  setSize(kWidth, kTop + kSong + audio::Keys::kHeight);
  Refresh();
  startTimerHz(kFramesPerSecond);
}

Desk::~Desk() {
  held_.removeListener(this);
  setLookAndFeel(nullptr);
}

void Desk::Refresh() {
  const auto* const instrument = session_.instrument();
  instrument_ = session_.on_bus() ? "Bus" : instrument ? instrument->name : "No instrument";
  choose_.setEnabled(!session_.on_bus());
  routes_ = RoutesOf(session_);
  route_.setEnabled(routes_.isNotEmpty());
  route_.setTitle(routes_.isEmpty()           ? juce::String("Goes to")
                  : routes_.startsWith("To ") ? "Goes t" + routes_.substring(1)
                                              : routes_);
  status_ = session_.Status();
  if (status_.isEmpty()) {
    const auto& playing = session_.engine().devices().playing;
    status_ = playing.isEmpty() ? "No sound output" : "Playing through " + playing;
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
    for (const auto& plugin : plugins) {
      const bool chosen = now && now->SameAs(project::Describe(plugin));
      menu.addItem(plugin.name, true, chosen, [this, plugin] { session_.SetInstrument(plugin); });
    }
  };
  add(session_.Instruments());
  if (const auto* const track = project::Find(session_.song(), session_.track());
      track && track->mover) {
    menu.addSeparator();
    add(session_.Others());
  }
  if (menu.getNumItems() == 0) menu.addItem("No instruments are installed", false, false, nullptr);
  return menu;
}

void Desk::Tick() {
  if (juce::Component::getCurrentlyModalComponent() != nullptr) keys_.LetGo();
  bar_.Tick();
  arrangement_.Tick();
  if (meter_.Take(session_.engine().TakePeak())) repaint(gauge_);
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

juce::PopupMenu SoundMenu(engine::Engine& engine) {
  const auto& devices = engine.devices();
  const auto& now = engine.choice();
  const auto choose = [&engine](auto change) {
    return [&engine, change] {
      auto choice = engine.choice();
      change(choice);
      engine.Choose(choice);
    };
  };

  juce::PopupMenu outputs;
  const auto output = [&](const juce::String& text, const juce::String& name) {
    outputs.addItem(text, true, now.output == name,
                    choose([name](engine::Choice& choice) { choice.output = name; }));
  };
  output("System output", {});
  for (const auto& name : devices.outputs) output(name, name);
  if (now.output.isNotEmpty() && !devices.outputs.contains(now.output))
    output(now.output + " (not connected)", now.output);

  juce::PopupMenu buffers;
  for (const int size : devices.buffers)
    buffers.addItem(
        juce::String(size) + " samples (" + juce::String(1000.0 * size / devices.rate, 1) + " ms)",
        true, size == devices.buffer,
        choose([size](engine::Choice& choice) { choice.buffer = size; }));
  if (devices.buffers.empty()) buffers.addItem("No sound output", false, false, nullptr);

  juce::PopupMenu keyboards;
  for (const auto& input : devices.inputs)
    keyboards.addItem(
        input.name + (input.on && input.open < input.connected ? " (in use by another app)"
                                                               : juce::String()),
        true, input.on, choose([input](engine::Choice& choice) {
          choice.off.removeString(input.name);
          if (input.on) choice.off.add(input.name);
        }));
  if (devices.inputs.empty()) keyboards.addItem("None connected", false, false, nullptr);

  juce::PopupMenu menu;
  menu.addSubMenu("Output", outputs);
  menu.addSubMenu("Buffer", buffers);
  menu.addSubMenu("Keyboards", keyboards);
  return menu;
}

}  // namespace studio
