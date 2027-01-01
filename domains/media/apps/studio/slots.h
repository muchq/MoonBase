#ifndef DOMAINS_MEDIA_APPS_STUDIO_SLOTS_H
#define DOMAINS_MEDIA_APPS_STUDIO_SLOTS_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

#include "domains/media/apps/studio/session.h"
#include "domains/media/libs/audio/ui/look.h"

namespace studio {

// A plug-in, as a key that is lit while it is on. A click opens its editor if it can, and the right
// button, or the arrow that is at its end under the mouse, its menu.
class Device final : public juce::Button {
 public:
  Device(const juce::String& id, std::function<bool()> open, std::function<void(Device&)> menu);

  void Show(const juce::String& name, bool on, bool trouble);
  // For where there is none, to add one.
  void ShowEmpty(const juce::String& name);
  void clicked(const juce::ModifierKeys& with) override;
  void mouseDown(const juce::MouseEvent& event) override;
  void mouseUp(const juce::MouseEvent& event) override;
  std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

 private:
  void paintButton(juce::Graphics& g, bool highlighted, bool pressed) override;

  const std::function<bool()> open_;  // Whether it could.
  const std::function<void(Device&)> menu_;
  juce::String text_;  // As shown.
  bool trouble_ = false, empty_ = false;
  bool arrow_ = false;  // Whether the mouse went down on it.
};

// The instrument of a track, and its effects as one slot. They are for whoever has this to place.
struct TrackSlots {
  using Open = std::function<void(juce::PopupMenu, juce::Component*)>;
  // `choose` is before either does something. `open` must outlive this.
  TrackSlots(Session& session, std::function<int()> track, std::function<void()> choose,
             const Open& open);

  void Refresh();
  void Place(juce::Rectangle<int> row);

  Session& session;
  const std::function<int()> track;
  Device instrument, effects;
};

// Where a menu opens, beside what it is of, for as long as that is there. Or under the mouse.
juce::PopupMenu::Options Beside(juce::Component* from);

// Shows the instrument of a track, if it can have one.
void ShowInstrument(Device& slot, const Session& session, int track);
// Adds a track, and says whether to ask at once what plays it: not if there is nothing to choose,
// nor if it isn't there yet, as the session waits for a plug-in.
bool AddTrackToAsk(Session& session);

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
