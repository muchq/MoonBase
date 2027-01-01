#include "domains/media/apps/studio/dialogs.h"

#include <utility>

namespace studio {
namespace {

class Question final : public juce::AlertWindow {
 public:
  Question(const juce::String& what, int enter)
      : AlertWindow("MuchQ Studio", what, juce::MessageBoxIconType::NoIcon), enter_(enter) {}

  // Before any of its buttons has the keys. Not a shortcut, which would work beside the one that
  // has.
  bool keyPressed(const juce::KeyPress& key) override {
    if (key != juce::KeyPress::returnKey) return AlertWindow::keyPressed(key);
    getButton(enter_)->triggerClick();
    return true;
  }

 private:
  const int enter_;
};

// For a question that has only one.
std::function<void(std::vector<juce::File>)> First(std::function<void(juce::File)> answer) {
  return [answer = std::move(answer)](const std::vector<juce::File>& files) {
    answer(files.empty() ? juce::File() : files[0]);
  };
}

}  // namespace

void ScreenDialogs::Ask(const juce::String& question, const juce::StringArray& buttons, int enter,
                        std::function<void(int)> answer) {
  auto window = std::make_unique<Question>(question, enter);
  // 0 is what it answers when it is closed.
  const int last = buttons.size() - 1;
  for (int i = 0; i <= last; ++i) {
    window->addButton(buttons[i], i == last ? 0 : i + 1);
    // Return presses the one that has the keys, so they go to this one first.
    window->getButton(i)->setExplicitFocusOrder(i == enter ? 1 : 2);
  }
  window.release()->enterModalState(
      true, juce::ModalCallbackFunction::create([last, answer = std::move(answer)](int button) {
        answer(button == 0 ? last : button - 1);
      }),
      true);
}

void ScreenDialogs::ChooseToOpen(const juce::String& title, const juce::File& start,
                                 std::function<void(juce::File)> answer) {
  Choose(title, start,
         juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
         "", First(std::move(answer)));
}

void ScreenDialogs::ChooseSounds(const juce::File& start,
                                 std::function<void(std::vector<juce::File>)> answer) {
  Choose("Import Audio", start,
         juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles |
             juce::FileBrowserComponent::canSelectMultipleItems,
         "*.wav;*.aif;*.aiff", std::move(answer));
}

void ScreenDialogs::ChooseToSave(const juce::String& title, const juce::File& suggested,
                                 std::function<void(juce::File)> answer) {
  Choose(title, suggested,
         juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles |
             juce::FileBrowserComponent::canSelectDirectories,
         "", First(std::move(answer)));
}

namespace {

class Progress final : public juce::AlertWindow {
 public:
  explicit Progress(const juce::String& what)
      : AlertWindow("MuchQ Studio", what, juce::MessageBoxIconType::NoIcon) {}

  // Return presses its only button otherwise.
  bool keyPressed(const juce::KeyPress& key) override {
    return key == juce::KeyPress::returnKey || AlertWindow::keyPressed(key);
  }
};

}  // namespace

void ScreenDialogs::ShowProgress(const juce::String& what, double& progress,
                                 std::function<void()> cancel) {
  progress_ = std::make_unique<Progress>(what);
  progress_->addProgressBarComponent(progress);
  progress_->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
  progress_->getButton(0)->setWantsKeyboardFocus(false);  // Or Return would press it.
  // It hears this too when EndProgress closes it.
  progress_->enterModalState(true, juce::ModalCallbackFunction::create(
                                       [window = juce::Component::SafePointer(progress_.get()),
                                        cancel = std::move(cancel)](int) {
                                         if (window != nullptr) cancel();
                                       }));
}

void ScreenDialogs::Choose(const juce::String& title, const juce::File& suggested, int flags,
                           const juce::String& only,
                           std::function<void(std::vector<juce::File>)> answer) {
  // On Linux the app's own windows go on behind it, so there may be one. It goes without a word.
  chooser_.reset();
  if (const auto last = std::exchange(answer_, std::move(answer))) last({});
  chooser_ = std::make_unique<juce::FileChooser>(title, suggested, only);
  chooser_->launchAsync(flags, [this](const juce::FileChooser& done) {
    const auto results = done.getResults();
    std::exchange(answer_, {})({results.begin(), results.end()});
  });
}

}  // namespace studio
