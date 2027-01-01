#ifndef DOMAINS_MEDIA_APPS_STUDIO_DEVICES_H
#define DOMAINS_MEDIA_APPS_STUDIO_DEVICES_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

#include "domains/media/apps/studio/session.h"
#include "domains/media/apps/studio/slots.h"
#include "domains/media/libs/audio/ui/controls.h"
#include "domains/media/libs/audio/ui/look.h"

namespace studio {

// What the chosen track has: its instrument, its effects in the order that the sound goes through
// them, and what it moves, if it does that. Or the effects of the main track. And how they are
// doing.
class Devices final : public juce::Component {
 public:
  static constexpr int kHeight = 9 * audio::look::kGrid;

  // Which must outlive this.
  explicit Devices(Session& session);
  ~Devices() override;

  std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

  // After a change in it.
  void Refresh();

  const juce::String& status() const { return status_; }

  // What the keys open.
  juce::PopupMenu MenuOf(int effect) { return EffectMenu(session_, effect); }
  juce::PopupMenu Adds() { return EffectsMenu(session_, session_.shown()); }
  // Beside what it is of.
  std::function<void(juce::PopupMenu, juce::Component&)> show = [](juce::PopupMenu menu,
                                                                   juce::Component& from) {
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(from));
  };

 private:
  struct Each {
    int id;
    std::unique_ptr<Device> key;
  };

  void paint(juce::Graphics& g) override;
  void resized() override;

  Session& session_;
  juce::String name_, status_, moves_;  // As shown.
  Device instrument_;
  std::vector<Each> effects_;
  audio::Key add_, targets_, turn_on_;
  juce::Rectangle<int> words_;
};

}  // namespace studio

#endif
