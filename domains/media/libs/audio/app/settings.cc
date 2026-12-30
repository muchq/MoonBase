#include "domains/media/libs/audio/app/settings.h"

#include <utility>

#include "domains/media/libs/audio/ui/brand.h"

namespace audio {
namespace {

using look::kGrid;

constexpr int kCard = 13 * kGrid;

juce::String Milliseconds(int samples, double rate) {
  return juce::String(1000.0 * samples / rate, 1) + " ms";
}

}  // namespace

Settings::Settings(Player& player, look::Backdrop& backdrop)
    : Sheet(backdrop, 1.0), player_(player) {
  setComponentID("settings");
  setTitle("Audio and MIDI");
  const auto row = [this](const char* name, const juce::String& shown,
                          juce::PopupMenu (Settings::*menu)()) {
    auto key = std::make_unique<Key>(
        "settings " + juce::String(name).toLowerCase(), name,
        [&shown](juce::Graphics& g, juce::Rectangle<int> area) {
          g.setFont(look::Type());
          g.drawText(shown, area.reduced(kGrid, 0), juce::Justification::centred, true);
        },
        [] {});
    key->onClick = [this, menu, key = key.get()] { OpenMenu((this->*menu)(), *key); };
    addAndMakeVisible(*key);
    return Row{name, std::move(key), {}};
  };
  rows_ = {row("Sound output", shown_[0], &Settings::Outputs),
           row("Buffer", shown_[1], &Settings::Buffers),
           row("MIDI inputs", shown_[2], &Settings::Inputs)};
  Refresh();
}

juce::PopupMenu Settings::Outputs() {
  juce::PopupMenu menu;
  const auto names = player_.Outputs();
  const auto& chosen = player_.output();
  const auto add = [&](const juce::String& text, const juce::String& name) {
    menu.addItem(text, true, name == chosen, [&player = player_, name] { player.SetOutput(name); });
  };
  add("System output", {});
  for (const auto& name : names) add(name, name);
  if (chosen.isNotEmpty() && !names.contains(chosen)) add(chosen + " (not connected)", chosen);
  return menu;
}

juce::PopupMenu Settings::Buffers() {
  juce::PopupMenu menu;
  menu.addItem("No sound output", false, false, nullptr);
  const auto sizes = player_.BufferSizes();
  if (!sizes.empty()) menu.clear();
  for (const int size : sizes)
    menu.addItem(juce::String(size) + " samples (" + Milliseconds(size, player_.SampleRate()) + ")",
                 true, size == player_.BufferSize(),
                 [&player = player_, size] { player.SetBufferSize(size); });
  return menu;
}

juce::PopupMenu Settings::Inputs() {
  juce::PopupMenu menu;
  const auto inputs = player_.Inputs();
  if (inputs.empty()) menu.addItem("None connected", false, false, nullptr);
  for (const auto& input : inputs) {
    const int busy = input.on ? input.connected - input.open : 0;
    juce::StringArray notes;
    if (input.connected > 1) notes.add(juce::String(input.connected) + " connected");
    if (busy > 0)
      notes.add((input.connected > 1 ? juce::String(busy) + " " : "") + "in use by another app");
    menu.addItem(input.name + (notes.isEmpty() ? "" : " (" + notes.joinIntoString(", ") + ")"),
                 true, input.on,
                 [&player = player_, input] { player.SetInput(input.name, !input.on); });
  }
  return menu;
}

juce::String Settings::Status() const {
  const auto playing = player_.Playing();
  if (playing.isEmpty()) return "No sound output. Connect one, or choose another.";
  return "Playing through " + playing + " at " + juce::String(player_.SampleRate() / 1000.0, 1) +
         " kHz";
}

void Settings::Refresh() {
  const auto inputs = player_.Inputs();
  int on = 0, connected = 0;
  for (const auto& input : inputs) {
    connected += input.connected;
    if (input.on) on += input.connected;
  }
  const int size = player_.BufferSize();
  shown_ = {player_.output().isEmpty() ? juce::String("System output") : player_.output(),
            size == 0 ? juce::String("None") : juce::String(size) + " samples",
            inputs.empty()    ? juce::String("None connected")
            : on == connected ? "All, " + juce::String(on)
                              : juce::String(on) + " of " + juce::String(connected)};
  repaint();
}

std::vector<juce::Rectangle<int>> Settings::Words() const {
  std::vector<juce::Rectangle<int>> all{title_, status_};
  for (const auto& row : rows_) all.push_back(row.area);
  return all;
}

void Settings::Arrange(juce::Rectangle<int> area, look::Backdrop::Layout& layout) {
  auto cards = area.removeFromBottom(kCard);
  area.removeFromBottom(2 * kGrid);
  layout.window = area;
  auto words = area.withSizeKeepingCentre(area.getWidth(), 11 * kGrid)
                   .withTrimmedLeft(6 * kGrid)
                   .withWidth(area.getWidth() * 55 / 100);  // Where the mist is.
  title_ = words.removeFromTop(7 * kGrid);
  status_ = words.removeFromTop(4 * kGrid);
  const int width = (cards.getWidth() - 4 * kGrid) / 3 / kGrid * kGrid;
  for (size_t i = 0; i < rows_.size(); ++i) {
    const bool last = i + 1 == rows_.size();
    const auto card = last ? cards : cards.removeFromLeft(width);
    cards.removeFromLeft(2 * kGrid);
    layout.cards.push_back(card);
    auto inside = card.reduced(2 * kGrid, 2 * kGrid);
    rows_[i].area = inside.removeFromTop(3 * kGrid);
    rows_[i].key->setBounds(inside.removeFromBottom(5 * kGrid));
  }
}

void Settings::DrawWords(juce::Graphics& g) {
  if (!words) return;
  DrawName(g, "Audio and MIDI", title_, 48.0f);
  g.setFont(look::Type().withPointHeight(16.0f));
  g.drawText(Status(), status_, juce::Justification::centredLeft, true);
  g.setFont(look::Type());
  for (const auto& row : rows_)
    g.drawText(row.name, row.area, juce::Justification::centredLeft, false);
}

}  // namespace audio
