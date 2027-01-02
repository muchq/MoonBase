#include <juce_gui_extra/juce_gui_extra.h>

#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "domains/media/apps/studio/about.h"
#include "domains/media/apps/studio/appearance.h"
#include "domains/media/apps/studio/commands.h"
#include "domains/media/apps/studio/desk.h"
#include "domains/media/apps/studio/dialogs.h"
#include "domains/media/apps/studio/files.h"
#include "domains/media/apps/studio/library.h"
#include "domains/media/apps/studio/render.h"
#include "domains/media/apps/studio/session.h"
#include "domains/media/apps/studio/settings.h"
#include "domains/media/apps/studio/splash.h"
#include "domains/media/apps/studio/transport.h"
#include "domains/media/libs/audio/app/icon.h"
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

juce::File Kept() { return Home().getChildFile("Studio.settings"); }
juce::File ToRender() { return Home().getChildFile("Plug-ins to render.xml"); }

juce::PropertiesFile::Options How() {
  juce::PropertiesFile::Options options;
  options.millisecondsBeforeSaving = 0;
  return options;
}

class Window final : public juce::DocumentWindow, private juce::Timer {
 public:
  // With the state that another had, or none.
  Window(Desk& desk, Commands& commands, const juce::String& state)
      : DocumentWindow({}, juce::Colours::black, allButtons), desk_(desk), commands_(commands) {
    setLookAndFeel(&look_);
    setUsingNativeTitleBar(true);
#if JUCE_MAC
    const auto of_the_app = commands_.OfTheApp();
    juce::MenuBarModel::setMacMainMenu(&commands_, &of_the_app);
#else
    setMenuBar(&commands_);
#endif
    setContentNonOwned(&desk_, true);
    setResizable(true, false);
    // Of what the system draws round it, if that is known yet.
    juce::BorderSize<int> frame;
    if (const auto known = getPeer()->getFrameSizeIfPresent()) frame = *known;
    setResizeLimits(getWidth() + frame.getLeftAndRight(), getHeight() + frame.getTopAndBottom(),
                    kMost, kMost);
    addKeyListener(&commands_.keys());
    addKeyListener(&desk_.keys());
    centreWithSize(getWidth(), getHeight());
    // Before a window manager gives it a frame, which would be taken off its size. But only what is
    // on a screen can fill it.
    const bool full = state.startsWith("fs ");
    restoreWindowStateFromString(full ? state.substring(3) : state);
    const auto screens = juce::Desktop::getInstance().getDisplays().getTotalBounds(true);
    setBounds(getBounds().constrainedWithin(frame.subtractedFrom(screens)));
    setVisible(true);
    audio::look::Backdrop backdrop{audio::look::kSlate};
    const auto icon = audio::IconOf(backdrop, DrawMark, 128);
    setIcon(icon);
    getPeer()->setIcon(icon);
    if (full) setFullScreen(true);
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

  // Once it has been somewhere else, or of another size, for a moment.
  std::function<void()> on_settled = [] {};

 private:
  static constexpr int kMost = 1 << 14, kSettlesMs = 500;

  void moved() override {
    DocumentWindow::moved();
    startTimer(kSettlesMs);
  }
  void resized() override {
    DocumentWindow::resized();
    startTimer(kSettlesMs);
  }
  void timerCallback() override {
    stopTimer();
    on_settled();
  }

  void closeButtonPressed() override {
    juce::JUCEApplicationBase::getInstance()->systemRequestedQuit();
  }
  void activeWindowStatusChanged() override {
    DocumentWindow::activeWindowStatusChanged();
    desk_.keys().LetGo();  // Those of the window that had the keys, which may say so late.
  }

  Desk& desk_;
  Commands& commands_;
  audio::look::LookAndFeel look_{TheTheme()};
};

// Something beside the song, which Escape closes.
class Page final : public juce::DocumentWindow {
 public:
  Page(const juce::String& title, std::unique_ptr<juce::Component> content,
       std::function<void()> on_close)
      : DocumentWindow(title, juce::Colours::black, closeButton), on_close_(std::move(on_close)) {
    setUsingNativeTitleBar(true);
    setContentOwned(content.release(), true);
    centreWithSize(getWidth(), getHeight());
    setVisible(true);
    getContentComponent()->grabKeyboardFocus();
  }

 private:
  void closeButtonPressed() override { on_close_(); }
  bool keyPressed(const juce::KeyPress& key) override {
    if (key != juce::KeyPress::escapeKey) return DocumentWindow::keyPressed(key);
    on_close_();
    return true;
  }

  const std::function<void()> on_close_;
};

// All that is open. In this order, so that each has what it needs until it has gone.
class Studio final {
 public:
  Studio()
      : session_(Program(), Home().getChildFile("Untitled").withFileExtension(kExtension),
                 {settings_.getValue("output"), settings_.getIntValue("buffer"),
                  juce::StringArray::fromLines(settings_.getValue("keyboards off"))}) {
    session_.favourite = settings_.getValue("instrument");
    session_.hidden = juce::StringArray::fromLines(settings_.getValue("hidden"));
    // For the menus and the questions.
    look_.setDefaultSansSerifTypeface(inter_->typeface);
    juce::LookAndFeel::setDefaultLookAndFeel(&look_);
    appearance_.Restore(settings_.getValue("appearance"));
    // The pictures on that page are only drawn once.
    appearance_.on_change = [this] { about_page_.reset(); };
    appearance_.on_choice = [this] { settings_.setValue("appearance", appearance_.Kept()); };
    session_.SetMetronome(settings_.getBoolValue("metronome"));
    transport_.SetCountsIn(settings_.getBoolValue("count in", true));
    desk_.SetTypes(settings_.getBoolValue("computer keyboard", true));
    desk_.on_types = [this](bool on) { settings_.setValue("computer keyboard", on); };
    desk_.ShowPiano(settings_.getBoolValue("piano", false));
    desk_.on_piano = [this](bool on) { settings_.setValue("piano", on); };
    commands_.piano = [this] { return desk_.piano(); };
    commands_.on_piano = [this](bool on) {
      desk_.ShowPiano(on);
      commands_.menuItemsChanged();
    };
    desk_.arrangement().Restore(settings_.getValue("layout"));
    desk_.arrangement().on_layout = [this] {
      settings_.setValue("layout", desk_.arrangement().Kept());
    };
    session_.on_change = transport_.on_change = [this] { Refresh(); };
    std::vector<juce::File> recent;
    for (const auto& each : juce::StringArray::fromLines(settings_.getValue("recent")))
      if (juce::File::isAbsolutePath(each)) recent.emplace_back(each);
    files_.SetRecent(std::move(recent));
    files_.on_recent = [this] { Refresh(); };
    commands_.on_settings = desk_.on_settings = [this] {
      Show(settings_page_, "Settings", [this] {
        return std::make_unique<Settings>(session_, library_, dialogs_, appearance_);
      });
    };
    commands_.on_about = [this] {
      Show(about_page_, "About MuchQ Studio", [this] {
        return std::make_unique<AboutPage>(
            [this] {
              return Details(session_.engine().devices(), library_.finds(), library_.looking());
            },
            Closing(about_page_));
      });
    };
    library_.on_change = [this] {
      settings_.setValue("folders", library_.folders().joinIntoString("\n"));
      if (!library_.looking()) Open();
    };
    library_.on_plugins = [this] {
      session_.SetInstalled(library_.finds().plugins, !library_.has_looked());
    };
    library_.on_progress = [this] { ShowProgress(); };
    // The first time, when every one is new. If that was cut short, the rest is done behind the
    // window.
    if (!remembered_.existsAsFile()) {
      // Its key must be over before it goes, and it may have gone by then.
      splash_ = std::make_unique<Splash>([this] {
        juce::MessageManager::callAsync(
            [this, splash = juce::Component::SafePointer(splash_.get())] {
              if (splash != nullptr) Open();
            });
      });
      splash_->addToDesktop(juce::ComponentPeer::windowAppearsOnTaskbar |
                            juce::ComponentPeer::windowHasDropShadow);
      splash_->centreWithSize(splash_->getWidth(), splash_->getHeight());
      splash_->setVisible(true);
      splash_->toFront(true);
    }
    library_.SetFolders(juce::StringArray::fromLines(settings_.getValue("folders")));
    Refresh();
    if (splash_ == nullptr) Open();
  }
  ~Studio() {
    KeepWindow();
    session_.on_change = transport_.on_change = [] {};
    juce::LookAndFeel::setDefaultLookAndFeel(nullptr);
  }

  void Quit() {
    // No song is open yet, and work that could be brought back stays.
    if (!window_) return juce::JUCEApplicationBase::quit();
    files_.Quit([] { juce::JUCEApplicationBase::quit(); });
  }
  void ToFront() {
    if (window_)
      window_->toFront(true);
    else if (splash_ != nullptr)
      splash_->toFront(true);
  }

 private:
  // Has the window in place of the splash, if there is one, and the last song.
  void Open() {
    splash_.reset();
    ShowProgress();
    if (window_) return;
    window_.emplace(desk_, commands_, settings_.getValue("window"));
    window_->on_settled = [this] { KeepWindow(); };
    Refresh();
    files_.Start(juce::File::createFileWithoutCheckingPath(last_));
  }
  void ShowProgress() {
    const auto& search = library_.search();
    if (splash_ != nullptr) splash_->Show(search);
    desk_.footer().ShowProgress(search.all > 0 ? Progress(search) : juce::String());
  }
  void Refresh() {
    desk_.Refresh();
    commands_.menuItemsChanged();
    if (window_)
      window_->setName(session_.name() + (session_.changed() ? " (unsaved)" : "") +
                       " - MuchQ Studio");
    const auto& choice = session_.engine().choice();
    settings_.setValue("output", choice.output);
    settings_.setValue("buffer", choice.buffer);
    settings_.setValue("keyboards off", choice.off.joinIntoString("\n"));
    // That one's work is offered back until another is open.
    if (session_.folder()) settings_.setValue("song", session_.folder()->getFullPathName());
    juce::StringArray recent;
    for (const auto& each : files_.recent()) recent.add(each.getFullPathName());
    settings_.setValue("recent", recent.joinIntoString("\n"));
    settings_.setValue("instrument", session_.favourite);
    settings_.setValue("hidden", session_.hidden.joinIntoString("\n"));
    settings_.setValue("metronome", session_.metronome());
    settings_.setValue("count in", transport_.counts_in());
  }
  // What was called from it must be over before it goes.
  std::function<void()> Closing(std::unique_ptr<Page>& page) {
    return [&page] {
      juce::MessageManager::callAsync([&page, open = juce::Component::SafePointer(page.get())] {
        if (open != nullptr) page.reset();
      });
    };
  }
  template <typename Make>
  void Show(std::unique_ptr<Page>& page, const juce::String& title, const Make& make) {
    if (page == nullptr) page = std::make_unique<Page>(title, make(), Closing(page));
    page->toFront(true);
  }
  void KeepWindow() {
    if (window_) settings_.setValue("window", window_->getWindowStateAsString());
  }

  juce::PropertiesFile settings_{Kept(), How()};
  Appearance appearance_;
  const juce::String last_ = settings_.getValue("song");  // Before this one takes its place.
  Session session_;
  Transport transport_{session_};
  Desk desk_{session_, transport_};
  const juce::SharedResourcePointer<audio::look::Inter> inter_;
  audio::look::LookAndFeel look_{desk_.theme()};
  ScreenDialogs dialogs_;
  Files files_{session_, dialogs_};
  Commands commands_{session_, files_, transport_, desk_.arrangement()};
  std::optional<Window> window_;  // Once the splash has gone.
  const juce::File remembered_ = Home().getChildFile("Plug-ins.xml");
  Library library_{Program(), remembered_, {ToRender()}};
  std::unique_ptr<Splash> splash_;
  std::unique_ptr<Page> settings_page_, about_page_;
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
  const auto folders = juce::PropertiesFile(studio::Kept(), studio::How()).getValue("folders");
  if (const auto code = studio::Render(argc, argv, studio::Program(),
                                       juce::StringArray::fromLines(folders), studio::ToRender()))
    return *code;
  juce::JUCEApplicationBase::createInstance = &studio::Make;
  return juce::JUCEApplicationBase::main(argc, const_cast<const char**>(argv));
}
