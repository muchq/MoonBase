#ifndef DOMAINS_MEDIA_APPS_STUDIO_DIALOGS_H
#define DOMAINS_MEDIA_APPS_STUDIO_DIALOGS_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <vector>

#include "domains/media/apps/studio/files.h"

namespace studio {

// On the screen.
class ScreenDialogs final : public Dialogs {
 public:
  void Ask(const juce::String& question, const juce::StringArray& buttons, int enter,
           std::function<void(int)> answer) override;
  void ChooseToOpen(const juce::String& title, const juce::File& start,
                    std::function<void(juce::File)> answer) override;
  void ChooseSounds(const juce::File& start,
                    std::function<void(std::vector<juce::File>)> answer) override;
  void ChooseToSave(const juce::String& title, const juce::File& suggested,
                    std::function<void(juce::File)> answer) override;
  void ShowProgress(const juce::String& what, double& progress,
                    std::function<void()> cancel) override;
  void EndProgress() override { progress_.reset(); }

 private:
  void Choose(const juce::String& title, const juce::File& suggested, int flags,
              const juce::String& only, std::function<void(std::vector<juce::File>)> answer);

  std::unique_ptr<juce::FileChooser> chooser_;
  std::function<void(std::vector<juce::File>)> answer_;  // Until it has.
  std::unique_ptr<juce::AlertWindow> progress_;
};

}  // namespace studio

#endif
