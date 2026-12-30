#ifndef DOMAINS_MEDIA_APPS_STUDIO_DIALOGS_H
#define DOMAINS_MEDIA_APPS_STUDIO_DIALOGS_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>

#include "domains/media/apps/studio/files.h"

namespace studio {

// On the screen.
class Windows final : public Dialogs {
 public:
  explicit Windows(juce::LookAndFeel& look) : look_(look) {}

  void Ask(const juce::String& question, const juce::StringArray& buttons, int enter,
           std::function<void(int)> answer) override;
  void ChooseToOpen(std::function<void(juce::File)> answer) override;
  void ChooseToSave(const juce::String& name, std::function<void(juce::File)> answer) override;

 private:
  void Choose(const juce::String& title, const juce::File& suggested, int flags,
              std::function<void(juce::File)> answer);

  juce::LookAndFeel& look_;
  std::unique_ptr<juce::FileChooser> chooser_;
  juce::File last_ = juce::File::getSpecialLocation(juce::File::userMusicDirectory);
};

}  // namespace studio

#endif
