#ifndef DOMAINS_MEDIA_APPS_STUDIO_APPEARANCE_H
#define DOMAINS_MEDIA_APPS_STUDIO_APPEARANCE_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

#include "domains/media/libs/audio/ui/look.h"

namespace studio {

// What every window is drawn with. It stays where it is as what is in it changes.
const audio::look::Theme& TheTheme();

// Of this and of what is in it, after another theme was chosen.
void TakeColours(juce::Component& component);

// For what has gone wrong, as text.
inline juce::Colour Warning(const audio::look::Theme& theme) {
  return theme.caps[0].interpolatedWith(theme.ink, 0.4f);
}

// Dark or light, or whichever the system is, also as that changes. One at a time.
class Appearance final : private juce::DarkModeSettingListener {
 public:
  enum class Choice { kSystem, kLight, kDark };

  Appearance();
  ~Appearance() override;

  Choice choice() const { return choice_; }
  void Choose(Choice choice);
  // To keep, and the same from that, or the system's from anything else.
  juce::String Kept() const;
  void Restore(const juce::String& kept);

  static const char* NameOf(Choice choice);

  void Refresh();  // After a change in the system.

  std::function<bool()> is_dark = [] { return juce::Desktop::getInstance().isDarkModeActive(); };
  // Once all that is open has another theme, and once one is chosen, which may be the same.
  std::function<void()> on_change = [] {}, on_choice = [] {};

 private:
  void darkModeSettingChanged() override { Refresh(); }

  Choice choice_ = Choice::kSystem;
};

}  // namespace studio

#endif
