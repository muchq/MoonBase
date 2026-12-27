#include "domains/media/libs/audio/ui/preset_bar.h"

#include <utility>

namespace audio {
namespace {

using look::kGrid;

constexpr int kStep = 5 * kGrid;
constexpr int kName = 38 * kGrid;
constexpr int kSave = 8 * kGrid;

juce::String Quoted(const juce::String& name) {
  return juce::String(juce::CharPointer_UTF8("\u201c")) + name +
         juce::String(juce::CharPointer_UTF8("\u201d"));
}

}  // namespace

class PresetBar::Key final : public juce::Button {
 public:
  using Picture = std::function<void(juce::Graphics&, juce::Rectangle<int>)>;

  Key(const char* id, const char* title, Picture picture, std::function<void()> action)
      : Button(title), picture_(std::move(picture)) {
    setComponentID(id);
    setWantsKeyboardFocus(false);  // The host's keys may be playing notes.
    onClick = std::move(action);
  }

 private:
  void paintButton(juce::Graphics& g, bool highlighted, bool pressed) override {
    look::Place(g, parts_->Key(getWidth(), getHeight(), pressed), getLocalBounds());
    g.setColour(highlighted ? look::kInk : look::kMuted);
    picture_(g, getLocalBounds().translated(0, pressed ? 1 : 0));
  }

  const Picture picture_;
  const juce::SharedResourcePointer<look::Parts> parts_;
};

PresetBar::PresetBar(Presets& presets) : presets_(presets) {
  setComponentID("presets");
  const auto chevron = [](float turns) {
    return [=](juce::Graphics& g, juce::Rectangle<int> area) {
      look::DrawChevron(g, area.toFloat().getCentre(), turns);
    };
  };
  const auto write = [](juce::Graphics& g, const juce::String& text, juce::Rectangle<int> area) {
    g.setFont(look::Type());
    g.drawText(text, area, juce::Justification::centred, true);
  };
  back_ =
      std::make_unique<Key>("preset back", "Previous preset", chevron(0.25f), [this] { Step(-1); });
  on_ = std::make_unique<Key>("preset on", "Next preset", chevron(-0.25f), [this] { Step(1); });
  save_ = std::make_unique<Key>(
      "preset save", "Save preset",
      [=](juce::Graphics& g, juce::Rectangle<int> area) { write(g, "Save", area); },
      [this] { Save(); });
  name_ = std::make_unique<Key>(
      "preset name", "Preset",
      [=, this](juce::Graphics& g, juce::Rectangle<int> area) {
        look::DrawChevron(g, area.removeFromRight(kStep).toFloat().getCentre(), 0.0f);
        g.setColour(look::kInk);
        write(g, name_->getButtonText(), area.withTrimmedLeft(kStep));
      },
      [this] {
        Menu().showMenuAsync(juce::PopupMenu::Options()
                                 .withTargetComponent(*name_)
                                 .withParentComponent(getTopLevelComponent())
                                 .withMinimumWidth(kName));
      });

  int x = 0;
  for (const auto& [key, width] : {std::pair{back_.get(), kStep},
                                   {name_.get(), kName},
                                   {on_.get(), kStep},
                                   {save_.get(), kSave}}) {
    addAndMakeVisible(*key);
    key->setBounds(x, 0, width, kHeight);
    x += width;
  }
  setSize(x, kHeight);

  typed_.setComponentID("preset typed");
  typed_.setJustification(juce::Justification::centred);
  typed_.onReturnKey = [this] { TakeName(); };
  typed_.onEscapeKey = [this] { StopNaming(); };
  Refresh();
  startTimerHz(10);
}

PresetBar::~PresetBar() = default;

juce::PopupMenu PresetBar::Menu() {
  // JUCE runs an action a moment after the click, when the editor may be gone.
  const auto later = [self = SafePointer<PresetBar>(this)](auto action) {
    return [=] {
      if (self != nullptr) action(*self);
    };
  };
  juce::PopupMenu menu;
  const auto current = presets_.current();
  menu.addSectionHeader("Built in");
  bool any = false;
  for (const auto& preset : presets_.All()) {
    if (!preset.factory && !std::exchange(any, true)) menu.addSectionHeader("Yours");
    menu.addItem(preset.name, true, preset == current,
                 later([=](PresetBar& bar) { bar.Load(preset); }));
  }
  const bool own = !current.factory && current.name.isNotEmpty();
  menu.addSeparator();
  menu.addItem("Save as...", later([](PresetBar& bar) { bar.AskName(false); }));
  menu.addItem("Rename...", own, false, later([](PresetBar& bar) { bar.AskName(true); }));
  menu.addItem("Delete", own, false, later([=](PresetBar& bar) {
                 bar.on_hint(bar.presets_.Delete()
                                 ? Quoted(current.name) + " is in the Deleted folder"
                                 : "Couldn't delete " + Quoted(current.name));
                 bar.Refresh();
               }));
  menu.addItem("Show folder", later([](PresetBar& bar) {
                 bar.presets_.folder().createDirectory();
                 bar.presets_.folder().revealToUser();
               }));
  return menu;
}

void PresetBar::Refresh() {
  const auto preset = presets_.current();
  auto text = preset.name.isNotEmpty() ? preset.name : juce::String("Untitled");
  if (preset.name.isNotEmpty() && presets_.Changed())
    text << juce::String(juce::CharPointer_UTF8(" \u00b7 edited"));
  name_->setButtonText(text);  // Repaints only if it differs.
}

void PresetBar::Load(const Preset& preset) {
  StopNaming();
  if (!presets_.Load(preset)) on_hint("Couldn't read " + Quoted(preset.name));
  Refresh();
}

void PresetBar::Step(int direction) {
  StopNaming();
  presets_.Step(direction);
  Refresh();
}

void PresetBar::Save() {
  if (typed_.getParentComponent() != nullptr) return TakeName();
  const auto saved = presets_.Save();
  if (saved == Presets::Saved::kNoName) return AskName(false);
  on_hint((saved == Presets::Saved::kYes ? "Saved " : "Couldn't save ") +
          Quoted(presets_.current().name));
  Refresh();
}

void PresetBar::AskName(bool rename) {
  renaming_ = rename;
  taken_ = {};
  name_->setVisible(false);
  addAndMakeVisible(typed_);
  typed_.setBounds(name_->getBounds().reduced(kGrid));
  typed_.applyFontToAllText(look::Type());
  typed_.setText(presets_.current().name, juce::dontSendNotification);
  typed_.selectAll();
  typed_.grabKeyboardFocus();
  on_hint("Type a name, then press Return");
  repaint();
}

void PresetBar::TakeName() {
  const auto name = typed_.getText();
  const auto saved = renaming_ ? presets_.Rename(name)
                               : presets_.SaveAs(name, taken_.isNotEmpty() && name == taken_);
  switch (saved) {
    case Presets::Saved::kYes:
      StopNaming();
      on_hint("Saved " + Quoted(presets_.current().name));
      break;
    case Presets::Saved::kNoName:
      on_hint("Type a name with a letter or number in it");
      break;
    case Presets::Saved::kExists:
      taken_ = name;
      on_hint(renaming_
                  ? "There is one called " + Quoted(name) + " already"
                  : "There is one called " + Quoted(name) + ". Press Return again to replace it");
      break;
    case Presets::Saved::kFailed:
      on_hint("Couldn't save " + Quoted(name));
      break;
  }
  Refresh();
}

void PresetBar::StopNaming() {
  if (typed_.getParentComponent() == nullptr) return;
  removeChildComponent(&typed_);
  name_->setVisible(true);
  on_hint({});
  repaint();
}

void PresetBar::paint(juce::Graphics& g) {
  if (typed_.getParentComponent() != nullptr)
    look::Place(g, parts_->Key(name_->getWidth(), name_->getHeight(), true), name_->getBounds());
}

}  // namespace audio
