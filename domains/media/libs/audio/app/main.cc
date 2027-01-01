#include <juce_gui_extra/juce_gui_extra.h>

#include <memory>

#include "domains/media/libs/audio/app/face.h"
#include "domains/media/libs/audio/app/icon.h"
#include "domains/media/libs/audio/ui/product.h"
#include "domains/media/libs/engine/midi_ports.h"

// The synth this is linked with, as an app of its own.
namespace audio {
namespace {

class Window final : public juce::DocumentWindow {
 public:
  explicit Window(Player& player)
      : DocumentWindow(player.synth().getName(), juce::Colours::black,
                       minimiseButton | closeButton),
        face_(player, Room()),
        look_(face_.editor().backdrop().theme()) {
    setLookAndFeel(&look_);  // For the menus, which open over all of it.
    setUsingNativeTitleBar(true);
    const auto icon = IconOf(face_.editor().backdrop(), face_.editor().mark(), 128);
    setIcon(icon);
    if (auto* const peer = getPeer()) peer->setIcon(icon);
    setContentNonOwned(&face_, true);
    setResizable(false, false);
    addKeyListener(&face_.keys());
    centreWithSize(getWidth(), getHeight());
    setVisible(true);
  }
  ~Window() override {
    removeKeyListener(&face_.keys());
    clearContentComponent();
    setLookAndFeel(nullptr);
  }

 private:
  static juce::Rectangle<int> Room() {
    return Room(juce::Desktop::getInstance().getDisplays().getPrimaryDisplay());
  }
  static juce::Rectangle<int> Room(const juce::Displays::Display* display) {
    constexpr int kTitleBar = 40;
    return display == nullptr
               ? juce::Rectangle<int>(4000, 4000)
               : display->userBounds.getSmallestIntegerContainer().withTrimmedTop(kTitleBar);
  }
  void childBoundsChanged(juce::Component* child) override {
    DocumentWindow::childBoundsChanged(child);
    if (isVisible())
      setBounds(
          Raised(getBounds(),
                 Room(juce::Desktop::getInstance().getDisplays().getDisplayForRect(getBounds()))));
  }
  void closeButtonPressed() override {
    juce::JUCEApplicationBase::getInstance()->systemRequestedQuit();
  }
  void activeWindowStatusChanged() override {
    DocumentWindow::activeWindowStatusChanged();
    if (!isActiveWindow()) face_.keys().LetGo();
  }

  Face face_;
  look::LookAndFeel look_;
};

class App final : public juce::JUCEApplication {
 public:
  const juce::String getApplicationName() override { return JucePlugin_Name; }
  const juce::String getApplicationVersion() override { return ThisProduct().version; }
  // Two would each save over what the other did.
  bool moreThanOneInstanceAllowed() override { return false; }
  void anotherInstanceStarted(const juce::String&) override {
    if (window_ != nullptr) window_->toFront(true);
  }

  void initialise(const juce::String&) override {
    juce::AudioProcessor::setTypeOfNextNewPlugin(juce::AudioProcessor::wrapperType_Standalone);
    synth_.reset(createPluginFilter());
    juce::AudioProcessor::setTypeOfNextNewPlugin(juce::AudioProcessor::wrapperType_Undefined);
    auto folder = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
#if JUCE_MAC
    folder = folder.getChildFile("Application Support");
#endif
    ports_ = std::make_unique<engine::SystemMidi>();
    player_ = std::make_unique<Player>(
        *synth_, *ports_,
        folder.getChildFile("MuchQ").getChildFile(JucePlugin_Name).getChildFile("App.settings"));
    window_ = std::make_unique<Window>(*player_);
  }

  void shutdown() override {
    window_.reset();
    player_.reset();
    ports_.reset();
    synth_.reset();
  }

 private:
  std::unique_ptr<juce::AudioProcessor> synth_;
  std::unique_ptr<engine::SystemMidi> ports_;
  std::unique_ptr<Player> player_;
  std::unique_ptr<Window> window_;
};

}  // namespace
}  // namespace audio

START_JUCE_APPLICATION(audio::App)
