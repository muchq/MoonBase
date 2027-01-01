#include "domains/media/apps/studio/settings.h"

#include <algorithm>
#include <array>
#include <tuple>
#include <utility>

#include "domains/media/apps/studio/choices.h"

namespace studio {
namespace {

namespace look = audio::look;
using look::kGrid;

constexpr int kRowHeight = 4 * kGrid, kKeyHeight = 5 * kGrid, kKeyWidth = 13 * kGrid;
constexpr int kTicksPerSecond = 10;

juce::String InMs(int samples, double rate) {
  return juce::String(samples) + " samples (" + juce::String(1000.0 * samples / rate, 1) + " ms)";
}

// A menu item that has the engine choose again, with `change`.
template <typename Change>
std::function<void()> Choosing(engine::Engine& engine, Change change) {
  return [&engine, change] {
    auto choice = engine.choice();
    change(choice);
    engine.Choose(choice);
  };
}

// Nothing is played here, so Tab can go to them.
void TakeKeys(audio::Key& key) {
  key.setWantsKeyboardFocus(true);
  key.setMouseClickGrabsKeyboardFocus(false);
}

}  // namespace

class Settings::Line final : public juce::Component {
 public:
  explicit Line(Settings& all)
      : key_("act", {}, audio::Showing(row_.key), [this, &all] { all.Act(number_); }), all_(all) {
    TakeKeys(key_);
    addChildComponent(key_);
  }

  void Show(int number, const Row& row) {
    number_ = number;
    const auto shown = [](const Row& of) {
      return std::tie(of.text, of.detail, of.key, of.heading, of.faint);
    };
    if (shown(row) == shown(row_)) return;
    row_ = row;
    key_.setTitle((row.key + " " + row.text).trim());
    key_.setVisible(row.key.isNotEmpty());
    setTitle(row.text + (row.detail.isEmpty() ? "" : ". " + row.detail));
    resized();
    repaint();
    key_.repaint();
  }

 private:
  std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override {
    return std::make_unique<juce::AccessibilityHandler>(*this, juce::AccessibilityRole::group);
  }
  void focusOfChildComponentChanged(FocusChangeType) override {
    if (key_.hasKeyboardFocus(false)) all_.list_.scrollToEnsureRowIsOnscreen(number_);
  }
  void resized() override {
    key_.setBounds(getLocalBounds().removeFromRight(kKeyWidth).reduced(0, 2));
  }
  void paint(juce::Graphics& g) override {
    const auto& theme = look::ThemeOf(*this);
    auto area = getLocalBounds().withTrimmedRight(row_.key.isEmpty() ? kGrid : kKeyWidth + kGrid);
    if (!row_.heading) area.removeFromLeft(kGrid);
    g.setFont(look::Type());
    const auto width = [&](const juce::String& text) {
      return static_cast<int>(juce::GlyphArrangement::getStringWidth(look::Type(), text)) + 2;
    };
    const int detail = std::min(width(row_.detail), area.getWidth() / 2);
    g.setColour(theme.muted);
    g.drawText(row_.detail, area.removeFromRight(detail), juce::Justification::centredRight, true);
    area.removeFromRight(kGrid);
    g.setColour(row_.faint ? theme.muted.withAlpha(0.6f) : theme.ink);
    g.drawText(row_.text, area, juce::Justification::centredLeft, true);
    if (row_.heading) {
      g.setColour(theme.muted.withAlpha(0.4f));
      g.fillRect(getLocalBounds().removeFromBottom(1));
    }
  }

  int number_ = 0;
  Row row_;
  audio::Key key_;
  Settings& all_;
};

Settings::Choice::Choice(const char* id, const char* title, std::function<juce::PopupMenu()> menu)
    : key(id, title, audio::Showing(text), [this, menu = std::move(menu)] {
        menu().showMenuAsync(
            juce::PopupMenu::Options().withTargetComponent(key).withMinimumWidth(key.getWidth()));
      }) {}

Settings::Settings(Session& session, Library& library, Dialogs& dialogs)
    : session_(session),
      library_(library),
      dialogs_(dialogs),
      output_("output", "Output", [this] { return Outputs(); }),
      buffer_("buffer", "Buffer", [this] { return Buffers(); }),
      keyboards_("keyboards", "Keyboards", [this] { return Keyboards(); }),
      instrument_("new tracks", "Instrument on new tracks", [this] { return Instruments(); }) {
  setLookAndFeel(&look_);
  for (auto* const each : {&output_, &buffer_, &keyboards_, &instrument_}) {
    TakeKeys(each->key);
    addAndMakeVisible(each->key);
    each->key.setExplicitFocusOrder(getNumChildComponents());  // The list is last.
  }
  list_.setComponentID("plug-ins");
  list_.setRowHeight(kRowHeight);
  list_.setWantsKeyboardFocus(false);  // Its keys do.
  list_.setColour(juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
  addAndMakeVisible(list_);
  setWantsKeyboardFocus(true);  // So that Tab goes from here to the first key.
  setSize(kWidth, kHeight);
  Refresh();
  startTimerHz(kTicksPerSecond);
}

Settings::~Settings() { setLookAndFeel(nullptr); }

void Settings::Refresh() {
  const auto& devices = session_.engine().devices();
  const auto& choice = session_.engine().choice();
  const auto show = [](Choice& each, const juce::String& text) {
    if (std::exchange(each.text, text) == text) return;
    each.key.setTitle(each.key.getName() + ": " + text);
    each.key.repaint();
  };
  show(output_, choice.output.isNotEmpty()     ? choice.output
                : devices.playing.isNotEmpty() ? "System output (" + devices.playing + ")"
                                               : juce::String("System output"));
  show(buffer_, devices.playing.isEmpty() ? juce::String("No sound output")
                                          : InMs(devices.buffer, devices.rate) + " at " +
                                                juce::String(devices.rate / 1000.0) + " kHz");
  juce::StringArray on;
  for (const auto& input : devices.inputs)
    if (input.on) on.add(input.name);
  show(keyboards_, devices.inputs.empty() ? juce::String("None connected")
                   : on.isEmpty()         ? juce::String("All off")
                                          : on.joinIntoString(", "));
  const auto wanted = session_.StartsWith();
  show(instrument_, wanted                           ? wanted->name
                    : session_.starts_with.isEmpty() ? juce::String("None")
                    : library_.looking()             ? juce::String("Looking for plug-ins")
                                                     : juce::String("One that isn't installed"));
  rows_ = Rows();
  list_.updateContent();
  // That only brings those to light that it had none for.
  for (int i = 0; i < getNumRows(); ++i)
    if (auto* const line = dynamic_cast<Line*>(list_.getComponentForRowNumber(i)))
      line->Show(i, rows_[static_cast<size_t>(i)]);
}

juce::PopupMenu Settings::Outputs() {
  auto& engine = session_.engine();
  const auto& now = engine.choice().output;
  const auto& outputs = engine.devices().outputs;
  juce::PopupMenu menu;
  const auto add = [&](const juce::String& text, const juce::String& name) {
    menu.addItem(text, true, now == name,
                 Choosing(engine, [name](auto& choice) { choice.output = name; }));
  };
  add("System output", {});
  for (const auto& name : outputs) add(name, name);
  if (now.isNotEmpty() && !outputs.contains(now)) add(now + " (not connected)", now);
  return menu;
}

juce::PopupMenu Settings::Buffers() {
  auto& engine = session_.engine();
  const auto& devices = engine.devices();
  juce::PopupMenu menu;
  for (const int size : devices.buffers)
    menu.addItem(InMs(size, devices.rate), true, size == devices.buffer,
                 Choosing(engine, [size](auto& choice) { choice.buffer = size; }));
  if (devices.buffers.empty()) menu.addItem("No sound output", false, false, nullptr);
  return menu;
}

juce::PopupMenu Settings::Keyboards() {
  auto& engine = session_.engine();
  juce::PopupMenu menu;
  for (const auto& input : engine.devices().inputs)
    menu.addItem(input.name + (input.on && input.open < input.connected ? " (in use by another app)"
                                                                        : juce::String()),
                 true, input.on, Choosing(engine, [input](auto& choice) {
                   choice.off.removeString(input.name);
                   if (input.on) choice.off.add(input.name);
                 }));
  if (engine.devices().inputs.empty()) menu.addItem("None connected", false, false, nullptr);
  return menu;
}

juce::PopupMenu Settings::Instruments() {
  const auto& now = session_.starts_with;
  juce::PopupMenu menu;
  menu.addItem("None", true, now.isEmpty(), [this] { session_.StartWith({}); });
  menu.addSeparator();
  AddPlugins(
      menu, session_.Instruments(),
      [&](const auto& plugin) { return plugin.createIdentifierString() == now; },
      [this](const auto& plugin) { session_.StartWith(plugin.createIdentifierString()); });
  return menu;
}

std::vector<Settings::Row> Settings::Rows() {
  std::vector<Row> rows;
  const auto heading = [&](const juce::String& text, const juce::String& detail,
                           const juce::String& key, std::function<void()> act) {
    rows.push_back({text, detail, key, std::move(act), true});
  };
  const auto& [plugins, skipped, gone] = library_.finds();
  heading("Folders", {}, "Add...", [this] { AddFolder(); });
  const auto shown = [](const juce::String& folder) {
    const auto home =
        juce::File::getSpecialLocation(juce::File::userHomeDirectory).getFullPathName() + "/";
    return folder.startsWith(home) ? "~/" + folder.substring(home.length()) : folder;
  };
  for (const auto& folder : SystemFolders())
    rows.push_back(
        {.text = shown(folder), .detail = "The system's", .faint = gone.contains(folder)});
  for (const auto& folder : library_.folders())
    rows.push_back({shown(folder), gone.contains(folder) ? "Not there now" : "", "Remove",
                    [this, folder] { library_.Remove(folder); }});

  const auto doing = library_.doing();
  heading("Left out", juce::String(skipped.size()), "Scan all again",
          [this] { library_.TryAllAgain(); });
  for (const auto& [file, broke] : skipped) {
    const auto name = juce::File::createFileWithoutCheckingPath(file).getFileName();
    if (file == doing)
      rows.push_back({name, "Trying it again"});
    else
      rows.push_back({name, broke ? "Crashed or hung" : "Nothing in it", "Try again",
                      [this, file] { library_.TryAgain(file); }});
  }

  heading(
      "Plug-ins",
      library_.looking()
          ? ("Looking at " + juce::File::createFileWithoutCheckingPath(doing).getFileName()).trim()
          : juce::String(plugins.size()),
      "Look again", [this] { library_.Look(); });
  for (const auto& plugin : plugins) {
    const bool hidden = session_.hidden.contains(plugin.createIdentifierString());
    juce::StringArray detail{plugin.manufacturerName, plugin.pluginFormatName};
    detail.removeEmptyStrings();
    rows.push_back({plugin.name, detail.joinIntoString(", "), hidden ? "Show" : "Hide",
                    [this, plugin, hidden] { session_.Hide(plugin, !hidden); }, false, hidden});
  }
  return rows;
}

void Settings::AddFolder() {
  dialogs_.ChooseToOpen("Add a folder of plug-ins", {},
                        [self = SafePointer(this)](const juce::File& folder) {
                          if (self != nullptr && folder != juce::File()) self->library_.Add(folder);
                        });
}

void Settings::Act(int row) {
  if (row < getNumRows())
    juce::MessageManager::callAsync(
        [self = SafePointer(this), act = rows_[static_cast<size_t>(row)].act] {
          if (self == nullptr) return;
          act();
          self->Refresh();
        });
}

juce::Component* Settings::refreshComponentForRow(int row, bool, juce::Component* there) {
  std::unique_ptr<juce::Component> line(there);
  if (row >= getNumRows()) return nullptr;
  if (line == nullptr) line = std::make_unique<Line>(*this);
  dynamic_cast<Line&>(*line).Show(row, rows_[static_cast<size_t>(row)]);
  return line.release();
}

void Settings::paint(juce::Graphics& g) {
  const auto& theme = backdrop_.theme();
  panel_.Place(g, {getLocalBounds(), {}, {left_, right_}, {}, 0, {}});
  g.setFont(look::Type());
  for (const auto* const each : {&output_, &buffer_, &keyboards_, &instrument_})
    audio::DrawText(g, theme, each->key.getName(), theme.ink, each->name,
                    juce::Justification::centredLeft);
}

void Settings::resized() {
  auto area = getLocalBounds().reduced(2 * kGrid);
  left_ = area.removeFromLeft(42 * kGrid);
  area.removeFromLeft(2 * kGrid);
  right_ = area;
  auto left = left_.reduced(2 * kGrid);
  for (auto* const each : {&output_, &buffer_, &keyboards_, &instrument_}) {
    each->name = left.removeFromTop(3 * kGrid);
    each->key.setBounds(left.removeFromTop(kKeyHeight));
    left.removeFromTop(2 * kGrid);
  }
  list_.setBounds(right_.reduced(2 * kGrid));
}

}  // namespace studio
