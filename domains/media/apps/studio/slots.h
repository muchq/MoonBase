#ifndef DOMAINS_MEDIA_APPS_STUDIO_SLOTS_H
#define DOMAINS_MEDIA_APPS_STUDIO_SLOTS_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

#include "domains/media/apps/studio/session.h"
#include "domains/media/libs/audio/ui/look.h"

namespace studio {

// A plug-in, as a key that is lit while it is on. A click opens its editor if it can, and the right
// button, or the arrow at its end, its menu.
class Device final : public juce::Button {
 public:
  // A `flat` one is for where there are many, with its arrow only under the mouse.
  Device(const juce::String& id, std::function<bool()> open, std::function<void(Device&)> menu,
         bool flat = false);

  void Show(const juce::String& name, bool on, bool trouble);
  // For where there is none, to add one.
  void ShowEmpty(const juce::String& name);
  void clicked(const juce::ModifierKeys& with) override;
  void mouseDown(const juce::MouseEvent& event) override;
  void mouseUp(const juce::MouseEvent& event) override;
  std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

 private:
  void paintButton(juce::Graphics& g, bool highlighted, bool pressed) override;
  void PaintFlat(juce::Graphics& g, bool highlighted);

  const std::function<bool()> open_;  // Whether it could.
  const std::function<void(Device&)> menu_;
  const bool flat_;
  juce::String text_;  // As shown.
  bool trouble_ = false, empty_ = false;
  bool arrow_ = false;  // Whether the mouse went down on it.
  const juce::SharedResourcePointer<audio::look::Parts> parts_;
};

// Opens the editor of a plug-in, if it plays.
bool OpenEditor(Session& session, int plugin);

// What could play a track.
juce::PopupMenu InstrumentsMenu(Session& session, int track);
// Of the instrument of a track, or those if it has none.
juce::PopupMenu InstrumentMenu(Session& session, int track);
// What could be added to a track, or to engine::kMix.
juce::PopupMenu EffectsMenu(Session& session, int track);
juce::PopupMenu EffectMenu(Session& session, int effect);
// Of all the effects of a track, or what could be added if it has none.
juce::PopupMenu ChainMenu(Session& session, int track);

}  // namespace studio

#endif
