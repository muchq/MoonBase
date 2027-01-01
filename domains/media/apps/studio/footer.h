#ifndef DOMAINS_MEDIA_APPS_STUDIO_FOOTER_H
#define DOMAINS_MEDIA_APPS_STUDIO_FOOTER_H

#include <juce_gui_basics/juce_gui_basics.h>

#include "domains/media/apps/studio/session.h"
#include "domains/media/libs/audio/ui/controls.h"
#include "domains/media/libs/audio/ui/look.h"

namespace studio {

// Under the song, how the chosen track is doing, and a key to turn on a plug-in that crashed.
class Footer final : public juce::Component {
 public:
  static constexpr int kHeight = 3 * audio::look::kGrid;

  // Which must outlive this.
  explicit Footer(Session& session);

  // After a change in it.
  void Refresh();
  // At the right, unless it is empty.
  void ShowProgress(const juce::String& progress);

 private:
  void paint(juce::Graphics& g) override;
  void resized() override;

  Session& session_;
  juce::String progress_;
  audio::Key turn_on_;
};

}  // namespace studio

#endif
