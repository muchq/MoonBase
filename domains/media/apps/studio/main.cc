#include <juce_gui_extra/juce_gui_extra.h>

#include <memory>
#include <utility>

#include "domains/media/apps/studio/commands.h"
#include "domains/media/apps/studio/desk.h"
#include "domains/media/apps/studio/dialogs.h"
#include "domains/media/apps/studio/files.h"
#include "domains/media/apps/studio/render.h"
#include "domains/media/apps/studio/search.h"
#include "domains/media/apps/studio/session.h"
#include "domains/media/apps/studio/transport.h"
#include "domains/media/libs/engine/helper.h"

namespace studio {
namespace {

// Everything that it keeps for itself.
juce::File Home() {
  auto folder = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
#if JUCE_MAC
  folder = folder.getChildFile("Application Support");
#endif
  return folder.getChildFile("MuchQ/Studio");
}

// Even if it was started by its name alone, from PATH.
juce::File Program() { return juce::File::getSpecialLocation(juce::File::hostApplicationPath); }

juce::PropertiesFile::Options Kept() {
  juce::PropertiesFile::Options options;
  options.millisecondsBeforeSaving = 0;
  return options;
}

class Window final : public juce::DocumentWindow {
 public:
  Window(Desk& desk, Commands& commands)
      : DocumentWindow({}, juce::Colours::black, minimiseButton | closeButton),
        desk_(desk),
        commands_(commands) {
    setUsingNativeTitleBar(true);
#if JUCE_MAC
    juce::MenuBarModel::setMacMainMenu(&commands_);
#else
    setMenuBar(&commands_);
#endif
    setContentNonOwned(&desk_, true);
    setResizable(false, false);
    addKeyListener(&commands_.keys());
    addKeyListener(&desk_.keys());
    centreWithSize(getWidth(), getHeight());
    setVisible(true);
  }
  ~Window() override {
    removeKeyListener(&desk_.keys());
    removeKeyListener(&commands_.keys());
    clearContentComponent();
#if JUCE_MAC
    juce::MenuBarModel::setMacMainMenu(nullptr);
#else
    setMenuBar(nullptr);
#endif
  }

 private:
  void closeButtonPressed() override {
    juce::JUCEApplicationBase::getInstance()->systemRequestedQuit();
  }
  void activeWindowStatusChanged() override {
    DocumentWindow::activeWindowStatusChanged();
    if (!isActiveWindow()) desk_.keys().LetGo();
  }

  Desk& desk_;
  Commands& commands_;
};

// All that is open. In this order, so that each has what it needs until it has gone.
class Studio final {
 public:
  Studio()
      : session_(Program(), Home().getChildFile("Untitled").withFileExtension(kExtension),
                 {settings_.getValue("output"), settings_.getIntValue("buffer"),
                  juce::StringArray::fromLines(settings_.getValue("keyboards off"))}) {
    session_.favourite = settings_.getValue("instrument");
    // For the menus and the questions.
    look_.setDefaultSansSerifTypeface(inter_->typeface);
    juce::LookAndFeel::setDefaultLookAndFeel(&look_);
    session_.SetMetronome(settings_.getBoolValue("metronome"));
    transport_.SetCountsIn(settings_.getBoolValue("count in", true));
    session_.on_change = transport_.on_change = [this] { Refresh(); };
    Refresh();
    files_.Start(juce::File::createFileWithoutCheckingPath(last_));
  }
  ~Studio() {
    session_.on_change = transport_.on_change = [] {};
    juce::LookAndFeel::setDefaultLookAndFeel(nullptr);
  }

  void Quit() {
    files_.Quit([] { juce::JUCEApplicationBase::quit(); });
  }
  void ToFront() { window_.toFront(true); }

 private:
  void Refresh() {
    desk_.Refresh();
    commands_.menuItemsChanged();
    window_.setName(session_.name() + (session_.changed() ? " (not saved)" : "") +
                    " - MuchQ Studio");
    const auto& choice = session_.engine().choice();
    settings_.setValue("output", choice.output);
    settings_.setValue("buffer", choice.buffer);
    settings_.setValue("keyboards off", choice.off.joinIntoString("\n"));
    // That one's work is offered back until another is open.
    if (session_.folder()) settings_.setValue("song", session_.folder()->getFullPathName());
    settings_.setValue("instrument", session_.favourite);
    settings_.setValue("metronome", session_.metronome());
    settings_.setValue("count in", transport_.counts_in());
  }

  juce::PropertiesFile settings_{Home().getChildFile("Studio.settings"), Kept()};
  const juce::String last_ = settings_.getValue("song");  // Before this one takes its place.
  Session session_;
  Transport transport_{session_};
  Desk desk_{session_, transport_};
  const juce::SharedResourcePointer<audio::look::Inter> inter_;
  audio::look::LookAndFeel look_{desk_.theme()};
  ScreenDialogs dialogs_;
  Files files_{session_, dialogs_};
  Commands commands_{session_, files_, transport_, desk_.arrangement()};
  Window window_{desk_, commands_};
  Search search_{Program(), Home().getChildFile("Plug-ins.xml"),
                 [this](const auto& found) { session_.SetInstalled(found); }};
};

class App final : public juce::JUCEApplication {
 public:
  const juce::String getApplicationName() override { return "MuchQ Studio"; }
  const juce::String getApplicationVersion() override { return STUDIO_VERSION; }
  // Two would each save over what the other did.
  bool moreThanOneInstanceAllowed() override { return false; }
  void anotherInstanceStarted(const juce::String&) override {
    if (studio_ != nullptr) studio_->ToFront();
  }

  void initialise(const juce::String&) override { studio_ = std::make_unique<Studio>(); }
  void systemRequestedQuit() override { studio_->Quit(); }
  void shutdown() override { studio_.reset(); }

 private:
  std::unique_ptr<Studio> studio_;
};

juce::JUCEApplicationBase* Make() { return new App(); }

}  // namespace
}  // namespace studio

int main(int argc, char** argv) {
  if (const auto code = engine::Help(argc, argv)) return *code;
  // It keeps its own list, as a plug-in that it has to skip could need only a screen.
  if (const auto code = studio::Render(argc, argv, studio::Program(),
                                       studio::Home().getChildFile("Plug-ins to render.xml")))
    return *code;
  juce::JUCEApplicationBase::createInstance = &studio::Make;
  return juce::JUCEApplicationBase::main(argc, const_cast<const char**>(argv));
}
