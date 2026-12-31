#ifndef DOMAINS_MEDIA_APPS_STUDIO_EFFECTS_H
#define DOMAINS_MEDIA_APPS_STUDIO_EFFECTS_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <vector>

#include "domains/media/apps/studio/session.h"
#include "domains/media/libs/audio/ui/controls.h"
#include "domains/media/libs/audio/ui/look.h"

namespace studio {

// The effects of the chosen track, or of the mix, as keys in the order that the sound goes through
// them. One is lit while it is on, and marked if something is wrong with it.
class Effects final : public juce::Component {
 public:
  enum class Of { kTrack, kMix };

  // Which must outlive this.
  Effects(Session& session, Of of);
  ~Effects() override;

  std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

  // After a change in it.
  void Refresh();

  // What the keys open.
  juce::PopupMenu MenuOf(int effect);
  juce::PopupMenu Adds();

 private:
  struct Each;

  // As the session has it, or none that it knows if there is no track, as that has the mix's
  // number.
  int track() const {
    if (of_ == Of::kMix) return engine::kMix;
    return session_.track() == 0 ? -1 : session_.track();
  }
  void paint(juce::Graphics& g) override;
  void resized() override;

  Session& session_;
  const Of of_;
  juce::String name_;  // As shown.
  std::vector<std::unique_ptr<Each>> all_;
  audio::Key add_;
  juce::Rectangle<int> words_;
};

}  // namespace studio

#endif
