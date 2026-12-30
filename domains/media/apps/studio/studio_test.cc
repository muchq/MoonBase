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

// The app itself, on a screen, for a player who has one plug-in.
class StudioTest : public ::testing::Test {
 protected:
  void SetUp() override {
    home.deleteRecursively();
    setenv("HOME", home.getFullPathName().toRawUTF8(), 1);
    unsetenv("XDG_CONFIG_HOME");
    ASSERT_TRUE(Runfile("EXAMPLE").copyDirectoryTo(home.getChildFile(".vst3/Example.vst3")));
  }
  void TearDown() override {
    if (app != 0) kill(app, SIGKILL), waitpid(app, nullptr, 0);
    home.deleteRecursively();
  }

  void Open() {
    auto program = Runfile("STUDIO").getFullPathName().toStdString();
    char* const arguments[] = {program.data(), nullptr};
    ASSERT_EQ(posix_spawn(&app, program.c_str(), nullptr, nullptr, arguments, environ), 0);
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
      std::ifstream command(process.path() / "cmdline");
      std::string program, argument;
      std::getline(command, program, '\0');
      std::getline(command, argument, '\0');
      if (argument == mode && program.ends_with("/MuchQ-Studio"))
        found.push_back(std::stoi(process.path().filename()));
    }
    return found;
  }

  const juce::ScopedJuceInitialiser_GUI juce_;
  const juce::File home = juce::File(::testing::TempDir()).getChildFile("home");
  const juce::File kept = home.getChildFile(".config/muchq-studio");
  engine::testing::Screen screen;
  pid_t app = 0;
};

TEST_F(StudioTest, OpensReadyToPlayAndCloses) {
  Open();
  EXPECT_TRUE(Until([&] { return screen.Shows("Untitled - MuchQ Studio"); }));
  EXPECT_EQ(Running("--engine").size(), 1u);
  // It found the plug-in and put it on the song.
  EXPECT_TRUE(Until([&] {
    return kept.getChildFile("Studio.settings").loadFileAsString().contains("VST3-Example");
  }));
  // Its editor, which the engine shows.
  EXPECT_TRUE(Until([&] {
    screen.Click("Untitled - MuchQ Studio", 290, 80);
    return screen.Shows("Example");
  }));
  screen.Close("Untitled - MuchQ Studio");
  EXPECT_EQ(Ends(), 0);
  EXPECT_TRUE(Until([&] { return Running("--engine").empty(); }));
  EXPECT_FALSE(project::HasAutosave(kept.getChildFile("Untitled.mqstudio")));
}

// Whichever of these the player hits without reading.
class WorkTest : public StudioTest, public ::testing::WithParamInterface<const char*> {};
INSTANTIATE_TEST_SUITE_P(Keys, WorkTest, ::testing::Values("Return", "Escape"));

TEST_P(WorkTest, IsNotLostWithoutAsking) {
  ASSERT_TRUE(project::Autosave({{{"Track 1", project::Plugin{"VST3", "Gone", "Nobody", 1, {}}}}},
                                kept.getChildFile("Untitled.mqstudio"))
                  .wasOk());
  Open();
  // What it kept is offered over the window.
  ASSERT_TRUE(Until([&] { return screen.Shows("MuchQ Studio"); }));
  screen.Press("MuchQ Studio", GetParam());
  EXPECT_TRUE(Until([&] { return screen.Shows("Untitled (not saved) - MuchQ Studio"); }));
  screen.Close("Untitled (not saved) - MuchQ Studio");
  ASSERT_TRUE(Until([&] { return screen.Shows("MuchQ Studio"); }));
  screen.Press("MuchQ Studio", "Escape");  // To cancel.
  EXPECT_TRUE(Until([&] { return !screen.Shows("MuchQ Studio"); }));
  EXPECT_TRUE(screen.Shows("Untitled (not saved) - MuchQ Studio"));
  EXPECT_TRUE(project::HasAutosave(kept.getChildFile("Untitled.mqstudio")));
}

}  // namespace
