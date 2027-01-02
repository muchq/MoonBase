#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

#include "domains/media/libs/engine/testing/screen.h"
#include "domains/media/libs/project/project.h"

extern char** environ;

namespace {

juce::File Runfile(const char* variable) {
  return juce::File::getCurrentWorkingDirectory().getChildFile(std::getenv(variable));
}

bool Until(const std::function<bool()>& so, int seconds = 30) {
  const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
  while (std::chrono::steady_clock::now() < end) {
    if (so()) return true;
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }
  return false;
}

// The app itself, on a screen, for a player who has a plug-in.
class StudioTest : public ::testing::Test {
 protected:
  void SetUp() override {
    home.deleteRecursively();
    setenv("HOME", home.getFullPathName().toRawUTF8(), 1);
    unsetenv("XDG_CONFIG_HOME");
    ASSERT_TRUE(Runfile("EXAMPLE").copyDirectoryTo(home.getChildFile(".vst3/Example.vst3")));
    ASSERT_TRUE(kept.createDirectory().wasOk());
  }
  void TearDown() override {
    if (app != 0) Crash();
    home.deleteRecursively();
  }

  void Set(const std::vector<std::pair<juce::String, juce::String>>& settings) const {
    juce::String values;
    for (const auto& [name, value] : settings)
      values << "<VALUE name=\"" << name << "\" val=\"" << value << "\"/>";
    ASSERT_TRUE(kept.getChildFile("Studio.settings")
                    .replaceWithText("<PROPERTIES>" + values + "</PROPERTIES>"));
  }
  void Open() {
    auto program = Runfile("STUDIO").getFullPathName().toStdString();
    char* const arguments[] = {program.data(), nullptr};
    ASSERT_EQ(posix_spawn(&app, program.c_str(), nullptr, nullptr, arguments, environ), 0);
  }
  void Crash() {
    kill(app, SIGKILL);
    waitpid(app, nullptr, 0);
    app = 0;
  }
  juce::String Settings() const { return kept.getChildFile("Studio.settings").loadFileAsString(); }
  static project::Project Song() {
    return {{{"Track 1", project::Plugin{"VST3", "Gone", "Nobody", 1, {}}}}};
  }
  // Its exit code, once it has gone.
  int Ends() {
    int status = -1;
    if (!Until([&] { return waitpid(app, &status, WNOHANG) == app; })) return -1;
    app = 0;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
  }
  // The processes that the app started as this.
  std::vector<int> Running(const std::string& mode) const {
    std::vector<int> found;
    for (const auto& process : std::filesystem::directory_iterator("/proc")) {
      std::ifstream command(process.path() / "cmdline"), environment(process.path() / "environ");
      std::string program, argument;
      std::getline(command, program, '\0');
      std::getline(command, argument, '\0');
      const std::string variables(std::istreambuf_iterator<char>(environment), {});
      if (argument == mode && program.ends_with("/MuchQ-Studio") &&
          variables.find("HOME=" + home.getFullPathName().toStdString()) != std::string::npos)
        found.push_back(std::stoi(process.path().filename()));
    }
    return found;
  }

  const juce::ScopedJuceInitialiser_GUI juce_;
  const juce::File home = juce::File(::testing::TempDir()).getChildFile("home");
  const juce::File kept = home.getChildFile(".config/MuchQ/Studio");
  engine::testing::Screen screen;
  pid_t app = 0;
};

TEST_F(StudioTest, OpensAndCloses) {
  Open();
  EXPECT_TRUE(Until([&] { return screen.Shows("Untitled - MuchQ Studio"); }));
  EXPECT_EQ(Running("--engine").size(), 1u);
  screen.Close("Untitled - MuchQ Studio");
  EXPECT_EQ(Ends(), 0);
  EXPECT_TRUE(Until([&] { return Running("--engine").empty(); }));
  EXPECT_FALSE(project::HasAutosave(kept.getChildFile("Untitled.mqstudio")));
}

// The first time every plug-in has to be opened, and one of them may take long.
class SplashTest : public StudioTest {
 protected:
  void SetUp() override {
    StudioTest::SetUp();
    const auto binary = home.getChildFile(".vst3/Hangs.vst3/Contents/x86_64-linux/Hangs.so");
    ASSERT_TRUE(binary.getParentDirectory().createDirectory().wasOk());
    ASSERT_TRUE(Runfile("HANGS").copyFileTo(binary));
  }
  static constexpr char kSplash[] = "Scanning Plug-ins", kWindow[] = "Untitled - MuchQ Studio";
};

TEST_F(SplashTest, IsInPlaceOfTheWindowUntilThePlayerGoesOnWithout) {
  Open();
  ASSERT_TRUE(Until([&] { return screen.Shows(kSplash); }));
  EXPECT_FALSE(Until([&] { return screen.Shows(kWindow); }, 1));
  ASSERT_TRUE(Until([&] { return Running("--scan").size() == 1; }));  // That one alone.
  screen.Press(kSplash, "Return");
  EXPECT_TRUE(Until([&] { return screen.Shows(kWindow); }));
  EXPECT_FALSE(screen.Shows(kSplash));
  // What it has found by then can be used.
  int x = 0, y = 0;
  ASSERT_TRUE(std::ifstream(std::getenv("INSTRUMENT_AT")) >> x >> y);
  EXPECT_TRUE(Until([&] {
    screen.Click(kWindow, x, y);
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    screen.Press(kWindow, "Down");
    screen.Press(kWindow, "Right");
    screen.Press(kWindow, "Return");
    return screen.Shows("Untitled (unsaved) - MuchQ Studio");
  }));
  EXPECT_EQ(Running("--scan").size(), 1u);
  EXPECT_TRUE(Until([&] { return project::HasAutosave(kept.getChildFile("Untitled.mqstudio")); }));
  // The next time it only has that one left.
  Crash();
  EXPECT_TRUE(Until([&] { return Running("--engine").empty(); }));
  Open();
  EXPECT_TRUE(Until([&] { return screen.Shows("MuchQ Studio"); }));  // Which offers the work.
  EXPECT_FALSE(screen.Shows(kSplash));
}

TEST_F(SplashTest, LosesNoWorkIfItIsClosed) {
  const auto untitled = kept.getChildFile("Untitled.mqstudio");
  ASSERT_TRUE(project::Autosave(Song(), untitled).wasOk());
  Open();
  ASSERT_TRUE(Until([&] { return screen.Shows(kSplash); }));
  screen.Close(kSplash);
  EXPECT_EQ(Ends(), 0);
  EXPECT_TRUE(project::HasAutosave(untitled));
}

TEST_F(StudioTest, IsAsBigAsThePlayerLeftIt) {
  const char* const title = "Untitled - MuchQ Studio";
  constexpr std::pair kBig(1300, 900);
  Open();
  ASSERT_TRUE(Until([&] { return screen.Shows(title); }));
  const auto first = screen.SizeOf(title);
  // Any bigger, but no smaller than everything has room in.
  const auto [least, most] = screen.LimitsOf(title);
  EXPECT_EQ(least, first);
  EXPECT_GT(most.first, 10'000);
  EXPECT_GT(most.second, 10'000);
  EXPECT_TRUE(Until([&] {
    screen.Resize(title, kBig.first, kBig.second);
    return screen.SizeOf(title) == kBig;
  }));
  screen.Close(title);
  EXPECT_EQ(Ends(), 0);
  Open();
  EXPECT_TRUE(Until([&] { return screen.SizeOf(title) == kBig; }));
}

TEST_F(StudioTest, KeepsTheSizeWhenItCrashes) {
  const char* const title = "Untitled - MuchQ Studio";
  Open();
  // It has nothing left to do by itself soon after that.
  ASSERT_TRUE(Until([&] { return screen.Shows(title); }));
  std::this_thread::sleep_for(std::chrono::seconds(1));
  screen.Resize(title, 1300, 900);
  EXPECT_TRUE(Until([&] { return Settings().contains("1300 900"); }, 10));
}

// As when the big screen that it was on has gone. This one is 1600 by 1200.
TEST_F(StudioTest, FitsOnTheScreenThereIs) {
  Set({{"window", "100 100 2500 1400"}});
  const char* const title = "Untitled - MuchQ Studio";
  Open();
  EXPECT_TRUE(Until([&] { return screen.SizeOf(title) == std::pair(1600, 1200); }))
      << screen.SizeOf(title).first << " by " << screen.SizeOf(title).second;
}

TEST_F(StudioTest, AClickUnderTheTracksAddsAnother) {
  Open();
  EXPECT_TRUE(Until([&] {
    screen.Click("Untitled - MuchQ Studio", 80, 225);
    return screen.Shows("Untitled (unsaved) - MuchQ Studio");
  }));
  project::Project song;
  EXPECT_TRUE(Until([&] {
    return project::OpenAutosave(kept.getChildFile("Untitled.mqstudio"), song).wasOk() &&
           song.tracks.size() >= 2;
  }));
}

// Whichever of these the player hits without reading.
class WorkTest : public StudioTest, public ::testing::WithParamInterface<const char*> {};
INSTANTIATE_TEST_SUITE_P(Keys, WorkTest, ::testing::Values("Return", "Escape"));

TEST_P(WorkTest, IsNotLostWithoutAsking) {
  ASSERT_TRUE(project::Autosave(Song(), kept.getChildFile("Untitled.mqstudio")).wasOk());
  Open();
  // What it kept is offered over the window.
  ASSERT_TRUE(Until([&] { return screen.Shows("MuchQ Studio"); }));
  screen.Press("MuchQ Studio", GetParam());
  EXPECT_TRUE(Until([&] { return screen.Shows("Untitled (unsaved) - MuchQ Studio"); }));
  screen.Close("Untitled (unsaved) - MuchQ Studio");
  ASSERT_TRUE(Until([&] { return screen.Shows("MuchQ Studio"); }));
  screen.Press("MuchQ Studio", "Escape");  // To cancel.
  EXPECT_TRUE(Until([&] { return !screen.Shows("MuchQ Studio"); }));
  EXPECT_TRUE(screen.Shows("Untitled (unsaved) - MuchQ Studio"));
  EXPECT_TRUE(project::HasAutosave(kept.getChildFile("Untitled.mqstudio")));
}

TEST_F(StudioTest, KeepsWorkByItselfAndOffersItAfterACrash) {
  // Where scripts/try-linux-plugin clicks too.
  int x = 0, y = 0;
  ASSERT_TRUE(std::ifstream(std::getenv("INSTRUMENT_AT")) >> x >> y);
  Open();
  // An instrument, from the menu.
  EXPECT_TRUE(Until([&] {
    screen.Click("Untitled - MuchQ Studio", x, y);
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    screen.Press("Untitled - MuchQ Studio", "Down");
    screen.Press("Untitled - MuchQ Studio", "Right");
    screen.Press("Untitled - MuchQ Studio", "Return");
    return screen.Shows("Untitled (unsaved) - MuchQ Studio");
  }));
  EXPECT_TRUE(Until([&] { return project::HasAutosave(kept.getChildFile("Untitled.mqstudio")); }));
  EXPECT_TRUE(Settings().contains("VST3-Example"));
  // Which the engine shows the editor of.
  EXPECT_TRUE(Until([&] {
    screen.Click("Untitled (unsaved) - MuchQ Studio", x, y);
    return screen.Shows("Example");
  }));
  Crash();
  EXPECT_TRUE(Until([&] { return Running("--engine").empty(); }));
  Open();
  EXPECT_TRUE(Until([&] { return screen.Shows("MuchQ Studio"); }));
}

TEST_F(StudioTest, OffersTheLastSongsWorkUntilItIsAnswered) {
  const auto song = home.getChildFile("Song.mqstudio");
  ASSERT_TRUE(project::Save(Song(), song).wasOk());
  ASSERT_TRUE(project::Autosave(Song(), song).wasOk());
  Set({{"song", song.getFullPathName()}});
  Open();
  EXPECT_TRUE(Until([&] { return screen.Shows("MuchQ Studio"); }));
  Crash();
  EXPECT_TRUE(Until([&] { return !screen.Shows("MuchQ Studio"); }));
  Open();
  EXPECT_TRUE(Until([&] { return screen.Shows("MuchQ Studio"); }));
  screen.Press("MuchQ Studio", "Return");
  EXPECT_TRUE(Until([&] { return screen.Shows("Song (unsaved) - MuchQ Studio"); }));
}

TEST_F(StudioTest, RemembersTheChoicesOfTheLastTime) {
  const std::vector<std::pair<juce::String, juce::String>> choices{
      {"output", "Gone"},        {"buffer", "96"},      {"keyboards off", "Broken"},
      {"instrument", "Unknown"}, {"hidden", "Another"}, {"folders", "/nowhere"},
      {"metronome", "1"},        {"count in", "0"},     {"recent", "/nowhere/Song.mqstudio"}};
  Set(choices);
  Open();
  EXPECT_TRUE(Until([&] { return screen.Shows("Untitled - MuchQ Studio"); }));
  screen.Close("Untitled - MuchQ Studio");
  EXPECT_EQ(Ends(), 0);
  for (const auto& [name, value] : choices)
    EXPECT_TRUE(Settings().contains("\"" + name + "\" val=\"" + value + "\"")) << name;
}

TEST_F(StudioTest, KeepsWhetherTheComputersKeysPlay) {
  const char* const title = "Untitled - MuchQ Studio";
  const auto says = [&](const char* value) {
    return Settings().contains(juce::String("\"computer keyboard\" val=\"") + value + "\"");
  };
  Set({{"computer keyboard", "0"}});
  Open();
  ASSERT_TRUE(Until([&] { return screen.Shows(title); }));
  screen.Click(title, 234, 44);
  EXPECT_TRUE(Until([&] { return says("1"); }, 10));
  screen.Click(title, 234, 44);
  EXPECT_TRUE(Until([&] { return says("0"); }, 10));
}

TEST_F(StudioTest, KeepsTheLayout) {
  const char* const title = "Untitled - MuchQ Studio";
  Set({{"layout", "both 300"}});
  Open();
  ASSERT_TRUE(Until([&] { return screen.Shows(title); }));
  screen.Click(title, 84, 76);  // The arrow beside Mixer.
  EXPECT_TRUE(Until([&] { return Settings().contains("\"layout\" val=\"mixer 300\""); }, 10));
}

TEST_F(StudioTest, KeepsTheAppearance) {
  const char* const title = "Untitled - MuchQ Studio";
  Set({{"appearance", "dark"}});
  Open();
  ASSERT_TRUE(Until([&] { return screen.Shows(title); }));
  screen.Click(title, 892, 43);  // The load, which opens the settings.
  ASSERT_TRUE(Until([&] { return screen.Shows("Settings"); }));
  const auto choose = [&](const juce::String& kept, const std::vector<const char*>& keys) {
    screen.Click("Settings", 184, 316);
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    for (const char* const key : keys) screen.Press("Settings", key);
    return Until([&] { return Settings().contains("\"appearance\" val=\"" + kept + "\""); }, 10);
  };
  EXPECT_TRUE(choose("light", {"Up", "Up", "Return"}));  // Of System, Light and Dark.
  EXPECT_TRUE(choose("dark", {"Up", "Return"}));
}

TEST_F(StudioTest, KeepsWhetherThePianoShows) {
  const char* const title = "Untitled - MuchQ Studio";
  Set({{"piano", "1"}});
  Open();
  ASSERT_TRUE(Until([&] { return screen.Shows(title); }));
  const auto choose = [&] {
    screen.Click(title, 341, 12);  // The View menu, which it is last in.
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    for (const char* const key : {"Up", "Return"}) screen.Press(title, key);
  };
  choose();
  EXPECT_TRUE(Until([&] { return Settings().contains("\"piano\" val=\"0\""); }, 10));
  choose();
  EXPECT_TRUE(Until([&] { return Settings().contains("\"piano\" val=\"1\""); }, 10));
}

TEST_F(StudioTest, FindsThePluginsInThePlayersFolders) {
  const auto disk = home.getChildFile("disk");
  ASSERT_TRUE(Runfile("FAULTY").copyDirectoryTo(disk.getChildFile("Faulty.vst3")));
  Set({{"folders", disk.getFullPathName()}});
  Open();
  EXPECT_TRUE(Until([&] {
    return kept.getChildFile("Plug-ins.xml").loadFileAsString().contains("disk/Faulty.vst3");
  }));
}

TEST_F(StudioTest, OpensTheSettingsAndAbout) {
  const char* const title = "Untitled - MuchQ Studio";
  Open();
  EXPECT_TRUE(Until([&] {
    screen.Click(title, 892, 43);
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    return screen.Shows("Settings");
  }));
  screen.Press("Settings", "Escape");
  EXPECT_TRUE(Until([&] { return !screen.Shows("Settings"); }));
  EXPECT_TRUE(Until([&] {
    screen.Click(title, 20, 12);  // The File menu.
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    for (const char* const key : {"Up", "Up", "Up", "Return"}) screen.Press(title, key);
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    return screen.Shows("About MuchQ Studio");
  }));
  screen.Close("About MuchQ Studio");
  EXPECT_TRUE(Until([&] { return !screen.Shows("About MuchQ Studio"); }));
  screen.Close(title);
  EXPECT_EQ(Ends(), 0);
}

// By its keys alone, as not every player has a mouse to hand.
TEST_F(StudioTest, KeepsWhatIsChosenInTheSettings) {
  const char* const title = "Untitled - MuchQ Studio";
  juce::VST3PluginFormatHeadless format;
  juce::OwnedArray<juce::PluginDescription> found;
  format.findAllTypesForFile(found, home.getChildFile(".vst3/Example.vst3").getFullPathName());
  const auto example = found[0]->createIdentifierString();
  Set({{"folders", "/nowhere"}});
  Open();
  ASSERT_TRUE(Until([&] { return kept.getChildFile("Plug-ins.xml").existsAsFile(); }));
  ASSERT_TRUE(Until([&] {
    screen.Click(title, 20, 12);  // The File menu.
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    for (const char* const key : {"Up", "Up", "Return"}) screen.Press(title, key);
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    return screen.Shows("Settings");
  }));
  const auto press = [&](const std::vector<const char*>& keys) {
    for (const char* const key : keys) {
      screen.Press("Settings", key);
      std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
  };
  // Past the four choices, and the key that adds a folder, to the one that takes this one out.
  press({"Tab", "Tab", "Tab", "Tab", "Tab", "Tab", "Return"});
  EXPECT_TRUE(Until([&] { return !Settings().contains("/nowhere"); })) << Settings();
  // What was left out is where that was, and the last plug-in two further.
  press({"Tab", "Tab", "Return"});
  EXPECT_TRUE(Until([&] { return Settings().contains("\"hidden\" val=\"" + example); }))
      << Settings();
}

}  // namespace
