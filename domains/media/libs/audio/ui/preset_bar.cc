#include "domains/media/libs/audio/ui/preset_bar.h"

#include <cstdint>
#include <utility>

#include "domains/media/libs/audio/ui/controls.h"

namespace audio {
namespace {

using look::kGrid;

constexpr int kStep = 5 * kGrid;
constexpr int kName = 38 * kGrid;
constexpr int kSave = 8 * kGrid;

constexpr int kAmount = 9 * kGrid;

// Showing five.
void DrawDice(juce::Graphics& g, juce::Rectangle<int> area) {
  const auto face = area.toFloat().withSizeKeepingCentre(20.0f, 20.0f);
  g.drawRoundedRectangle(face, 4.0f, 2.0f);
  for (const auto [x, y] :
       {std::pair{0.28f, 0.28f}, {0.72f, 0.28f}, {0.5f, 0.5f}, {0.28f, 0.72f}, {0.72f, 0.72f}})
    g.fillEllipse(juce::Rectangle(4.0f, 4.0f).withCentre(face.getRelativePoint(x, y)));
}

// An arrow that turns back on itself.
void DrawBack(juce::Graphics& g, juce::Rectangle<int> area) {
  const auto centre = area.toFloat().getCentre();
  juce::Path path;
  path.startNewSubPath(-4.0f, -9.0f);
  path.lineTo(-8.0f, -5.0f);
  path.lineTo(-4.0f, -1.0f);
  path.startNewSubPath(-8.0f, -5.0f);
  path.lineTo(2.0f, -5.0f);
  path.cubicTo(10.0f, -5.0f, 10.0f, 7.0f, 2.0f, 7.0f);
  path.lineTo(-4.0f, 7.0f);
  g.strokePath(
      path, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
      juce::AffineTransform::translation(centre.translated(0.0f, 1.0f)));
}

juce::String Percent(float amount) { return juce::String(juce::roundToInt(100 * amount)) + "%"; }

constexpr char kAsk[] = "Type a name, then press Return";

juce::String Quoted(const juce::String& name) {
  constexpr int kMost = 32;
  const auto shown = name.length() <= kMost ? name
                                            : name.substring(0, kMost - 1).trimEnd() +
                                                  juce::String(juce::CharPointer_UTF8("\u2026"));
  return juce::String(juce::CharPointer_UTF8("\u201c")) + shown +
         juce::String(juce::CharPointer_UTF8("\u201d"));
}

}  // namespace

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
        g.setColour(look::ThemeOf(*this).ink);
        write(g, name_->getButtonText(), area.withTrimmedLeft(kStep));
      },
      [this] { OpenMenu(Menu(), *name_); });

  int x = 0;
  const auto place = [&](Key& key, int width) {
    addAndMakeVisible(key);
    key.setBounds(x, 0, width, kHeight);
    x += width;
  };
  place(*back_, kStep);
  place(*name_, kName);
  place(*on_, kStep);
  place(*save_, kSave);
  if (!presets_.chances().empty()) {
    dice_ = std::make_unique<Key>("randomize", "Randomize", DrawDice, [this] { Randomize(); });
    amount_ = std::make_unique<Key>(
        "randomize amount", "Randomize amount",
        [=, this](juce::Graphics& g, juce::Rectangle<int> area) {
          look::DrawChevron(g, area.removeFromRight(3 * kGrid).toFloat().getCentre(), 0.0f);
          write(g, amount_->getButtonText(), area.withTrimmedLeft(kGrid));
        },
        [this] { OpenMenu(Amounts(), *amount_); });
    undo_ = std::make_unique<Key>("randomize undo", "Undo randomize", DrawBack, [this] { Undo(); });
    x += kGrid;
    place(*dice_, kStep);
    place(*amount_, kAmount);
    place(*undo_, kStep);
  }
  setSize(x, kHeight);

  typed_.setComponentID("preset typed");
  typed_.setJustification(juce::Justification::centred);
  typed_.onReturnKey = [this] { TakeName(); };
  typed_.onTextChange = [this] { on_note(kAsk); };
  typed_.onEscapeKey = [this] { StopNaming(); };
  Refresh();
  startTimerHz(10);
}

PresetBar::~PresetBar() = default;

juce::Rectangle<int> PresetBar::Named() const { return name_->getBounds(); }

juce::PopupMenu PresetBar::Amounts() {
  juce::PopupMenu menu;
  menu.addSectionHeader("How far to go");
  for (const float amount : {0.05f, 0.1f, 0.25f, 0.5f, 0.75f, 1.0f})
    menu.addItem(Percent(amount), true, amount == presets_.amount(),
                 [=, self = SafePointer<PresetBar>(this)] {
                   if (self == nullptr) return;
                   self->presets_.SetAmount(amount);
                   self->Refresh();
                 });
  return menu;
}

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
  if (dice_ == nullptr) return;
  amount_->setButtonText(Percent(presets_.amount()));
  undo_->setEnabled(presets_.CanUndo());
  undo_->setAlpha(undo_->isEnabled() ? 1.0f : 0.5f);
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
  if (saved == Presets::Saved::kYes) {
    on_hint("Saved " + Quoted(presets_.current().name));
    return Refresh();
  }
  AskName(false);
  if (saved == Presets::Saved::kNoName) return;
  taken_ = presets_.current().name;  // Already being replaced.
  on_note(Failure("save", taken_));
}

void PresetBar::Randomize() {
  StopNaming();
  presets_.Randomize(presets_.amount(),
                     static_cast<std::uint32_t>(juce::Random::getSystemRandom().nextInt()));
  on_hint("The arrow brings back the sound before");
  Refresh();
}

void PresetBar::Undo() {
  StopNaming();
  presets_.Undo();
  on_hint({});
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
  on_note(kAsk);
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
      on_note("Type a name with a letter or number in it");
      break;
    case Presets::Saved::kExists:
      taken_ = name;
      on_note(renaming_
                  ? "There is one called " + Quoted(name) + " already"
                  : "There is one called " + Quoted(name) + ". Press Return again to replace it");
      break;
    case Presets::Saved::kFailed:
      on_note(Failure(renaming_ ? "rename" : "save", name));
      break;
  }
  Refresh();
}

void PresetBar::StopNaming() {
  if (typed_.getParentComponent() == nullptr) return;
  removeChildComponent(&typed_);
  name_->setVisible(true);
  on_hint({});
  on_note({});
  repaint();
}

juce::String PresetBar::Failure(const char* tried, const juce::String& name) const {
  const auto home = juce::File::getSpecialLocation(juce::File::userHomeDirectory);
  const auto folder = presets_.NearestFolder();
  return "Couldn't " + juce::String(tried) + " " + Quoted(name) +
         ".\nThe disk may be full, or this folder locked:\n" +
         (folder.isAChildOf(home) ? "~/" + folder.getRelativePathFrom(home)
                                  : folder.getFullPathName());
}

void PresetBar::paint(juce::Graphics& g) {
  if (typed_.getParentComponent() != nullptr)
    look::Place(g, parts_->Key(look::ThemeOf(*this), name_->getWidth(), name_->getHeight(), true),
                name_->getBounds());
}

}  // namespace audio
