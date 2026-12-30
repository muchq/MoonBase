#include "domains/media/apps/studio/dialogs.h"

#include <utility>

namespace studio {

void Windows::Ask(const juce::String& question, const juce::StringArray& buttons, int enter,
                  std::function<void(int)> answer) {
  auto window = std::make_unique<juce::AlertWindow>("MuchQ Studio", question,
                                                    juce::MessageBoxIconType::NoIcon);
  window->setLookAndFeel(&look_);
  // 0 is what it answers when it is closed.
  const int last = buttons.size() - 1;
  for (int i = 0; i <= last; ++i)
    window->addButton(buttons[i], i == last ? 0 : i + 1,
                      i == enter ? juce::KeyPress(juce::KeyPress::returnKey) : juce::KeyPress());
  window.release()->enterModalState(
      true, juce::ModalCallbackFunction::create([last, answer = std::move(answer)](int button) {
        answer(button == 0 ? last : button - 1);
      }),
      true);
}

void Windows::ChooseToOpen(std::function<void(juce::File)> answer) {
  Choose("Open a song", last_,
         juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
         std::move(answer));
}

void Windows::ChooseToSave(const juce::String& name, std::function<void(juce::File)> answer) {
  Choose("Save the song", last_.getChildFile(name + kExtension),
         juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles |
             juce::FileBrowserComponent::canSelectDirectories,
         std::move(answer));
}

void Windows::Choose(const juce::String& title, const juce::File& suggested, int flags,
                     std::function<void(juce::File)> answer) {
  chooser_ = std::make_unique<juce::FileChooser>(title, suggested);
  chooser_->launchAsync(flags, [this, answer = std::move(answer)](const juce::FileChooser& done) {
    const auto chosen = done.getResult();
    if (chosen != juce::File()) last_ = chosen.getParentDirectory();
    answer(chosen);
  });
}

}  // namespace studio
