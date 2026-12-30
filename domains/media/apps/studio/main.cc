#include <juce_gui_extra/juce_gui_extra.h>

#include <memory>
#include <utility>

#include "domains/media/apps/studio/commands.h"
#include "domains/media/apps/studio/desk.h"
#include "domains/media/apps/studio/dialogs.h"
#include "domains/media/apps/studio/files.h"
#include "domains/media/apps/studio/search.h"
#include "domains/media/apps/studio/session.h"
#include "domains/media/libs/engine/helper.h"

namespace studio {
namespace {

// Everything that it keeps for itself.
juce::File Home() {
  const auto folder = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
#if JUCE_MAC
  return folder.getChildFile("Application Support/MuchQ Studio");
#else
  return folder.getChildFile("muchq-studio");
#endif
}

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
    setLookAndFeel(&look_);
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
    setLookAndFeel(nullptr);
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
  audio::look::LookAndFeel look_{desk_.theme()};
};

// All that is open. In this order, so that each has what it needs until it has gone.
class Studio final {
 public:
  Studio()
      : session_(Program(), Home().getChildFile("Untitled").withFileExtension(kExtension),
                 {settings_.getValue("output"), settings_.getIntValue("buffer"),
                  juce::StringArray::fromLines(settings_.getValue("keyboards off"))}) {
    session_.favourite = settings_.getValue("instrument");
    session_.on_change = [this] { Refresh(); };
    Refresh();
    files_.Start(juce::File::createFileWithoutCheckingPath(last_));
  }
  ~Studio() {
    session_.on_change = [] {};
  }

  void Quit() {
    files_.Quit([] { juce::JUCEApplicationBase::quit(); });
  }
  void ToFront() { window_.toFront(true); }

 private:
  static juce::File Program() {
    return juce::File::getSpecialLocation(juce::File::currentExecutableFile);
  }

  void Refresh() {
    desk_.Refresh();
    commands_.menuItemsChanged();
    window_.setName(session_.name() + (session_.changed() ? " (not saved)" : "") +
                    " - MuchQ Studio");
    const auto& choice = session_.engine().choice();
    settings_.setValue("output", choice.output);
    settings_.setValue("buffer", choice.buffer);
    settings_.setValue("keyboards off", choice.off.joinIntoString("\n"));
    settings_.setValue("song", session_.folder() ? session_.folder()->getFullPathName() : "");
    if (const auto& tracks = session_.engine().tracks(); !tracks.empty())
      settings_.setValue("instrument", tracks.begin()->second.plugin.createIdentifierString());
  }

  juce::PropertiesFile settings_{Home().getChildFile("Studio.settings"), Kept()};
  const juce::String last_ = settings_.getValue("song");  // Before this one takes its place.
  Session session_;
  Desk desk_{session_, [this](audio::Key& key) {
               SoundMenu(session_.engine())
                   .showMenuAsync(juce::PopupMenu::Options().withTargetComponent(key));
             }};
  audio::look::LookAndFeel look_{desk_.theme()};
  Windows dialogs_{look_};
  Files files_{session_, dialogs_};
  Commands commands_{session_, files_};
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

  void initialise(const juce::String&) override {
    // For the menus and the questions too, whatever fonts there are here.
    juce::LookAndFeel::getDefaultLookAndFeel().setDefaultSansSerifTypeface(inter_->typeface);
    studio_ = std::make_unique<Studio>();
  }
  void systemRequestedQuit() override { studio_->Quit(); }
  void shutdown() override { studio_.reset(); }

 private:
  const juce::SharedResourcePointer<audio::look::Inter> inter_;
  std::unique_ptr<Studio> studio_;
};

juce::JUCEApplicationBase* Make() { return new App(); }

}  // namespace
}  // namespace studio

int main(int argc, char** argv) {
  if (const auto code = engine::Help(argc, argv)) return *code;
  juce::JUCEApplicationBase::createInstance = &studio::Make;
  return juce::JUCEApplicationBase::main(argc, const_cast<const char**>(argv));
}
