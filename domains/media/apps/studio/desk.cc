#include "domains/media/apps/studio/desk.h"

#include <algorithm>
#include <initializer_list>
#include <utility>

namespace studio {
namespace {

namespace look = audio::look;
using look::kGrid;

constexpr int kKeyHeight = 5 * kGrid;
constexpr int kFramesPerSecond = 30;
constexpr float kQuietest = -60.0f;  // Decibels, at the foot of the meter.
constexpr float kFall = 0.03f;       // Of the meter, in a frame.

// `text` may change later.
audio::Sketch Showing(const juce::String& text) {
  return [&text](juce::Graphics& g, juce::Rectangle<int> area) {
    g.setFont(look::Type());
    g.drawText(text, area.reduced(kGrid, 0), juce::Justification::centred, true);
  };
}

}  // namespace

Desk::Desk(Session& session, Transport& transport)
    : session_(session),
      choose_("instrument", "Instrument", Showing(instrument_),
              [this] {
                Instruments().showMenuAsync(
                    juce::PopupMenu::Options().withTargetComponent(choose_).withMinimumWidth(
                        choose_.getWidth()));
              }),
      edit_("editor", "Open editor", audio::Words("Open editor"),
            [this] { session_.ShowEditor(); }),
      turn_on_("turn on", "Turn on", audio::Words("Turn on"), [this] { session_.TurnOn(); }),
      bar_(session, transport),
      arrangement_(session, transport),
      keys_(held_, backdrop_, [this] {
        SoundMenu(session_.engine())
            .showMenuAsync(juce::PopupMenu::Options().withTargetComponent(
                keys_.findChildWithID("app settings")));
      }) {
  setLookAndFeel(&look_);
  for (juce::Component* const each : std::initializer_list<juce::Component*>{
           &choose_, &edit_, &turn_on_, &bar_, &arrangement_, &keys_})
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
  instrument_ = instrument ? instrument->name : "No instrument";
  status_ = session_.Status();
  if (status_.isEmpty()) {
    const auto& playing = session_.engine().devices().playing;
    status_ = playing.isEmpty() ? "No sound output" : "Playing through " + playing;
  }
  edit_.setEnabled(session_.playing());
  turn_on_.setVisible(session_.off());
  bar_.Refresh();
  arrangement_.Refresh();
  repaint();
}

juce::PopupMenu Desk::Instruments() {
  juce::PopupMenu menu;

  const auto* const now = session_.instrument();
  for (const auto& plugin : session_.Instruments()) {
    const auto described = project::Describe(plugin);
    const bool chosen = now && now->format == described.format && now->name == described.name &&
                        now->manufacturer == described.manufacturer && now->id == described.id;
    menu.addItem(plugin.name, true, chosen, [this, plugin] { session_.SetInstrument(plugin); });
  }
  if (menu.getNumItems() == 0) menu.addItem("No instruments are installed", false, false, nullptr);
  return menu;
}

void Desk::Tick() {
  if (juce::Component::getCurrentlyModalComponent() != nullptr) keys_.LetGo();
  bar_.Tick();
  arrangement_.Tick();
  const float decibels = juce::Decibels::gainToDecibels(session_.engine().TakePeak(), kQuietest);
  const float level =
      std::max(std::clamp(1.0f - decibels / kQuietest, 0.0f, 1.0f), std::max(0.0f, level_ - kFall));
  if (level == std::exchange(level_, level)) return;
  repaint(meter_);
}

void Desk::handleNoteOn(juce::MidiKeyboardState*, int channel, int note, float velocity) {
  session_.Play(juce::MidiMessage::noteOn(channel, note, velocity));
}

void Desk::handleNoteOff(juce::MidiKeyboardState*, int channel, int note, float velocity) {
  session_.Play(juce::MidiMessage::noteOff(channel, note, velocity));
}

void Desk::paint(juce::Graphics& g) {
  const auto& theme = backdrop_.theme();
  look::Place(g, backdrop_.PageFor({getLocalBounds(), {}, {card_, song_}, {}}).panel,
              getLocalBounds());
  g.setFont(look::Type());
  audio::DrawText(g, theme, status_, theme.ink, words_, juce::Justification::centredLeft);
  g.setColour(theme.track);
  g.fillRoundedRectangle(meter_.toFloat(), 3.0f);
  g.setColour(level_ >= 1.0f ? theme.caps[0] : theme.blue);
  g.fillRoundedRectangle(meter_.toFloat().withWidth(static_cast<float>(meter_.getWidth()) * level_),
                         3.0f);
}

void Desk::resized() {
  auto area = getLocalBounds();
  keys_.setBounds(area.removeFromBottom(audio::Keys::kHeight));
  song_ = area.removeFromBottom(kSong).reduced(2 * kGrid, kGrid);
  auto song = song_.reduced(2 * kGrid, kGrid);
  bar_.setBounds(song.removeFromTop(kKeyHeight));
  song.removeFromTop(kGrid);
  arrangement_.setBounds(song);
  card_ = area.reduced(2 * kGrid).withTrimmedBottom(-kGrid);
  auto inside = card_.reduced(2 * kGrid, kGrid);
  meter_ = inside.removeFromBottom(kGrid);
  auto row = inside.withSizeKeepingCentre(inside.getWidth(), kKeyHeight);
  choose_.setBounds(row.removeFromLeft(24 * kGrid));
  row.removeFromLeft(kGrid);
  edit_.setBounds(row.removeFromLeft(14 * kGrid));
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
