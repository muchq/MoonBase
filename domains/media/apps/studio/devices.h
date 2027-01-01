#ifndef DOMAINS_MEDIA_APPS_STUDIO_DEVICES_H
#define DOMAINS_MEDIA_APPS_STUDIO_DEVICES_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

#include "domains/media/apps/studio/session.h"
#include "domains/media/libs/audio/ui/controls.h"
#include "domains/media/libs/audio/ui/look.h"

namespace studio {

// A plug-in, as a key that is lit while it is on. A click opens its editor if it can, and the right
// button, or the arrow at its end, its menu.
class Device final : public juce::Button {
 public:
  Device(const juce::String& id, std::function<bool()> open, std::function<void(Device&)> menu);

  void Show(const juce::String& name, bool on, bool trouble);
  void clicked(const juce::ModifierKeys& with) override;
  void mouseDown(const juce::MouseEvent& event) override;
  void mouseUp(const juce::MouseEvent& event) override;
  std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

 private:
  void paintButton(juce::Graphics& g, bool highlighted, bool pressed) override;

  const std::function<bool()> open_;  // Whether it could.
  const std::function<void(Device&)> menu_;
  juce::String text_;   // As shown.
  bool arrow_ = false;  // Whether the mouse went down on it.
  const juce::SharedResourcePointer<audio::look::Parts> parts_;
};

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
  juce::PopupMenu MenuOf(int effect);
  juce::PopupMenu Adds();
  juce::PopupMenu Instruments();
  juce::PopupMenu InstrumentMenu();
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

  bool Open(int plugin);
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
