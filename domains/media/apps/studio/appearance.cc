#include "domains/media/apps/studio/appearance.h"

namespace studio {
namespace {

namespace look = audio::look;

look::Theme& Shown() {
  static look::Theme theme = look::kSlate;
  return theme;
}

void TakeColours(juce::LookAndFeel& look) {
  if (auto* const ours = dynamic_cast<look::LookAndFeel*>(&look)) ours->TakeColours();
}

void TakeColours(juce::Component& component) {
  TakeColours(component.getLookAndFeel());
  for (auto* const child : component.getChildren()) TakeColours(*child);
}

}  // namespace

const look::Theme& TheTheme() { return Shown(); }

Appearance::Appearance() { juce::Desktop::getInstance().addDarkModeSettingListener(this); }
Appearance::~Appearance() { juce::Desktop::getInstance().removeDarkModeSettingListener(this); }

const char* Appearance::NameOf(Choice choice) {
  return choice == Choice::kLight ? "Light" : choice == Choice::kDark ? "Dark" : "System";
}

void Appearance::Choose(Choice choice) {
  choice_ = choice;
  Refresh();
  on_choice();
}

juce::String Appearance::Kept() const { return juce::String(NameOf(choice_)).toLowerCase(); }

void Appearance::Restore(const juce::String& kept) {
  Choose(kept == "light" ? Choice::kLight : kept == "dark" ? Choice::kDark : Choice::kSystem);
}

void Appearance::Refresh() {
  const bool dark = choice_ == Choice::kDark || (choice_ == Choice::kSystem && is_dark());
  const auto& theme = dark ? look::kSlate : look::kChalk;
  if (TheTheme().panel == theme.panel) return;
  Shown() = theme;
  auto& desktop = juce::Desktop::getInstance();
  TakeColours(desktop.getDefaultLookAndFeel());
  for (int i = 0; i < desktop.getNumComponents(); ++i) {
    auto& window = *desktop.getComponent(i);
    TakeColours(window);
    window.sendLookAndFeelChange();
  }
  on_change();
}

}  // namespace studio
