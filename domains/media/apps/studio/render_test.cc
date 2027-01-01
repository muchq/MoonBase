#include "domains/media/apps/studio/render.h"

#include <gtest/gtest.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <chrono>
#include <csignal>
#include <cstdlib>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "domains/media/apps/studio/answers.h"
#include "domains/media/apps/studio/files.h"
#include "domains/media/apps/studio/session.h"
#include "domains/media/libs/engine/exporter.h"
#include "domains/media/libs/engine/testing/faults.h"
#include "domains/media/libs/project/project.h"

extern char** environ;

namespace studio {
namespace {

constexpr engine::Tick kBeat = engine::kTicksPerBeat;

juce::File Runfile(const char* variable) {
  return juce::File::getCurrentWorkingDirectory().getChildFile(std::getenv(variable));
}

// The app's own program, run from a script: no screen, and no sound card.
class RenderTest : public ::testing::Test {
 protected:
  void SetUp() override {
    home.deleteRecursively();
    setenv("HOME", home.getFullPathName().toRawUTF8(), 1);
    setenv("KEYBOARD", "/dev/null", 1);
    unsetenv("XDG_CONFIG_HOME");
    setenv("DISPLAY", "none", 1);  // JUCE opens :0 without it.
    for (const auto& [variable, name] : {std::pair("EXAMPLE", "Example"),
                                         {"FAULTY", "Faulty"},
                                         {"FAULTY_EFFECT", "FaultyEffect"}}) {
      const auto bundle = home.getChildFile(".vst3").getChildFile(name).withFileExtension(".vst3");
      ASSERT_TRUE(Runfile(variable).copyDirectoryTo(bundle));
      juce::OwnedArray<juce::PluginDescription> found;
      format.findAllTypesForFile(found, bundle.getFullPathName());
      ASSERT_EQ(found.size(), 1);
      installed.add(*found[0]);
    }
  }
  void TearDown() override { home.deleteRecursively(); }

  // A tune on the first plug-in and a note under it on the other.
  project::Project Song(int note = 60) const {
    return {.tracks = {Track(1, project::Describe(installed[0]),
                             {{0, kBeat, 60, 100}, {kBeat, kBeat, 67, 80}}),
                       Track(2, project::Describe(installed[1]),
                             {{0, 2 * kBeat, static_cast<std::uint8_t>(note), 100}})},
            .tempo = {{0, 100}, {kBeat, 140}}};
  }
  static project::Track Track(int id, const project::Plugin& plugin,
                              std::vector<engine::Note> notes) {
    return {.name = "Track " + juce::String(id),
            .instrument = plugin,
            .id = id,
            .clips = {{.id = 1, .name = "", .length = 2 * kBeat, .notes = std::move(notes)}},
            .places = {{1, 0, 2 * kBeat}}};
  }
  void Save(const project::Project& project) const {
    ASSERT_TRUE(project::Save(project, song).wasOk());
  }

  struct Run {
    int code;
    juce::String said;
  };
  static Run Start(const juce::StringArray& program) {
    juce::StringArray command{"timeout", "60"};
    command.addArray(program);
    juce::ChildProcess process;
    if (!process.start(command)) return {-1, "It never started"};
    const auto said = process.readAllProcessOutput().trim();
    return {process.waitForProcessToFinish(30000) ? static_cast<int>(process.getExitCode()) : -1,
            said};
  }
  static Run Runs(const juce::StringArray& arguments) {
    juce::StringArray program{Runfile("STUDIO").getFullPathName()};
    program.addArray(arguments);
    return Start(program);
  }
  Run Renders() const {
    return Runs({"render", song.getFullPathName(), "-o", wav.getFullPathName()});
  }
  // The same in a group of its own, as a shell starts it.
  pid_t Spawn() const {
    std::string words[] = {Runfile("STUDIO").getFullPathName().toStdString(), "render",
                           song.getFullPathName().toStdString(), "-o",
                           wav.getFullPathName().toStdString()};
    std::vector<char*> arguments;
    for (auto& word : words) arguments.push_back(word.data());
    arguments.push_back(nullptr);
    posix_spawnattr_t group;
    posix_spawnattr_init(&group);
    posix_spawnattr_setflags(&group, POSIX_SPAWN_SETPGROUP);
    pid_t running = 0;
    EXPECT_EQ(posix_spawn(&running, words[0].c_str(), nullptr, &group, arguments.data(), environ),
              0);
    posix_spawnattr_destroy(&group);
    return running;
  }
  static int Wait(pid_t running) {
    int status = -1;
    waitpid(running, &status, 0);
    return status;
  }
  static bool Until(const std::function<bool()>& so) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (!so() && std::chrono::steady_clock::now() < end)
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    return so();
  }
  int Beside() const {
    return wav.getParentDirectory().getNumberOfChildFiles(juce::File::findFilesAndDirectories);
  }

  static juce::AudioBuffer<float> Read(const juce::File& file) {
    if (!file.existsAsFile()) return {2, 0};
    juce::WavAudioFormat format;
    const std::unique_ptr<juce::AudioFormatReader> reader(
        format.createReaderFor(file.createInputStream().release(), true));
    if (reader == nullptr) return {2, 0};
    juce::AudioBuffer<float> audio(2, static_cast<int>(reader->lengthInSamples));
    reader->read(&audio, 0, audio.getNumSamples(), 0, true, true);
    return audio;
  }

  const juce::ScopedJuceInitialiser_GUI juce_;
  const juce::File home = juce::File(::testing::TempDir()).getChildFile("home");
  const juce::File song = home.getChildFile("Song.mqstudio");
  const juce::File wav = home.getChildFile("out/Song.wav");
  juce::VST3PluginFormatHeadless format;
  juce::Array<juce::PluginDescription> installed;
};

TEST_F(RenderTest, WritesTheSamplesThatTheAppExports) {
  Save(Song());
  const auto run = Renders();
  EXPECT_EQ(run.code, 0);
  EXPECT_EQ(run.said, "");
  const auto rendered = Read(wav);

  Answers dialogs;
  dialogs.folder = home.getChildFile("App.wav");
  Session session(Runfile("SILENT_ENGINE"), home.getChildFile("Untitled.mqstudio"));
  Files files(session, dialogs);
  session.SetInstalled(installed);
  ASSERT_TRUE(session.Open(song).wasOk());
  const auto until = [&](const std::function<bool()>& so) {
    return Until([&] {
      session.engine().Tick();
      files.Tick();
      return so();
    });
  };
  ASSERT_TRUE(until([&] {
    session.Select(1);
    const bool one = session.playing();
    session.Select(2);
    return one && session.playing() && session.engine().devices().rate > 0;
  }));
  files.Export(Part::kSong);
  ASSERT_TRUE(until([&] { return dialogs.exports > 0 && dialogs.progress == nullptr; }));
  EXPECT_TRUE(dialogs.asked.isEmpty()) << dialogs.asked[0];
  const auto exported = Read(dialogs.folder);

  EXPECT_GT(rendered.getMagnitude(0, rendered.getNumSamples()), 0.1f);
  EXPECT_TRUE(rendered == exported);
}

TEST_F(RenderTest, NamesAPluginThatIsMissing) {
  auto project = Song();
  project.tracks[1].instrument->name = "Gone";
  project.tracks[1].instrument->id = 1;
  Save(project);
  const auto run = Renders();
  EXPECT_EQ(run.code, 1);
  EXPECT_EQ(run.said, "Track 2 can't play: Gone isn't installed.");
  EXPECT_FALSE(wav.getParentDirectory().exists());

  project.tracks[0].instrument = {};
  Save(project);
  EXPECT_EQ(Renders().said,
            "Track 1 can't play: it has no instrument.\nTrack 2 can't play: Gone isn't installed.");
  project.tracks[0] = Song().tracks[0];

  project.tracks[1].places.clear();  // As then there is nothing to miss.
  Save(project);
  EXPECT_EQ(Renders().code, 0);
}

TEST_F(RenderTest, NamesASoundFileThatIsMissing) {
  auto project = Song();
  project.tracks.push_back(
      {.name = "Hits",
       .instrument = {},
       .id = 3,
       .clips =
           {{.id = 1, .name = "Hit", .length = kBeat, .audio = project::Audio{"Hit.wav", 1.0}}},
       .places = {{.clip = 1, .start = kBeat, .length = kBeat}},
       .audio = true});
  Save(project);
  const auto run = Renders();
  EXPECT_EQ(run.code, 1);
  EXPECT_EQ(run.said, "Can't read Hit.wav.");
}

TEST_F(RenderTest, FindsPluginsInThePlayersFolders) {
  const auto disk = home.getChildFile("disk");
  ASSERT_TRUE(disk.createDirectory().wasOk());
  ASSERT_TRUE(home.getChildFile(".vst3/Faulty.vst3").moveFileTo(disk.getChildFile("Faulty.vst3")));
  Save(Song());
  EXPECT_EQ(Renders().code, 1);
  const auto settings = home.getChildFile(".config/MuchQ/Studio/Studio.settings");
  ASSERT_TRUE(settings.create().wasOk());
  ASSERT_TRUE(settings.replaceWithText("<PROPERTIES><VALUE name=\"folders\" val=\"" +
                                       disk.getFullPathName() + "\"/></PROPERTIES>"));
  EXPECT_EQ(Renders().code, 0);
}

TEST_F(RenderTest, NamesAnEffectThatIsMissing) {
  auto project = Song();
  project.tracks[1].effects = {{7, project::Describe(installed[2])}};
  Save(project);
  EXPECT_EQ(Renders().code, 0);
  project.tracks[1].effects[0].plugin.name = "Gone";
  project.tracks[1].effects[0].plugin.id = 1;
  Save(project);
  ASSERT_TRUE(wav.deleteFile());
  const auto run = Renders();
  EXPECT_EQ(run.code, 1);
  EXPECT_EQ(run.said, "Gone isn't installed.");
  EXPECT_FALSE(wav.exists());
}

TEST_F(RenderTest, NamesAPluginThatCrashesAndLeavesWhatWasThere) {
  Save(Song(engine::testing::kAborts));
  ASSERT_TRUE(wav.create().wasOk() && wav.replaceWithText("The last one"));
  const auto run = Renders();
  EXPECT_EQ(run.code, 1);
  EXPECT_EQ(run.said, "Faulty crashed.");
  EXPECT_EQ(wav.loadFileAsString(), "The last one");
  EXPECT_EQ(Beside(), 1);
}

// One could crash only for want of a screen, and the app would skip it from then on.
TEST_F(RenderTest, LeavesWhatTheAppKnowsOfPluginsAlone) {
  Save(Song());
  EXPECT_EQ(Renders().code, 0);
  EXPECT_FALSE(home.getChildFile(".config/MuchQ/Studio/Plug-ins.xml").exists());
}

TEST_F(RenderTest, WarnsOfWorkThatIsNotSaved) {
  Save(Song());
  ASSERT_TRUE(project::Autosave(Song(62), song).wasOk());
  const auto run = Renders();
  EXPECT_EQ(run.code, 0);
  EXPECT_EQ(run.said, "Song has unsaved changes. Rendering the last saved version.");
}

// A shell ends a loop of them only if the signal is what ended this one.
TEST_F(RenderTest, CleansUpWhenItIsStopped) {
  Save(Song(engine::testing::kHangs));
  const auto running = Spawn();
  ASSERT_GT(running, 0);
  EXPECT_TRUE(Until([&] { return Beside() > 0; }));
  kill(-running, SIGTERM);
  const int status = Wait(running);
  EXPECT_TRUE(WIFSIGNALED(status));
  EXPECT_EQ(WTERMSIG(status), SIGTERM);
  EXPECT_FALSE(wav.getParentDirectory().exists());
}

TEST_F(RenderTest, GoesOnThroughASignalThatNohupHasItIgnore) {
  Save(Song(engine::testing::kHangs));
  std::signal(SIGHUP, SIG_IGN);
  const auto running = Spawn();
  ASSERT_GT(running, 0);
  std::signal(SIGHUP, SIG_DFL);
  EXPECT_TRUE(Until([&] { return Beside() > 0; }));
  kill(-running, SIGHUP);
  std::this_thread::sleep_for(std::chrono::milliseconds(300));
  EXPECT_EQ(waitpid(running, nullptr, WNOHANG), 0);
  EXPECT_GT(Beside(), 0);
  kill(-running, SIGTERM);
  const int status = Wait(running);
  EXPECT_TRUE(WIFSIGNALED(status));
  EXPECT_EQ(WTERMSIG(status), SIGTERM);
}

TEST(WasStoppedTest, IsNotACrash) {
  const engine::Exporter::End well{juce::Result::ok()}, crashed{juce::Result::fail("It crashed")};
  EXPECT_TRUE(WasStopped(SIGINT, std::nullopt));
  EXPECT_TRUE(WasStopped(SIGINT, crashed));
  EXPECT_FALSE(WasStopped(SIGINT, well));
  EXPECT_FALSE(WasStopped(0, crashed));
}

TEST_F(RenderTest, HasFinishedOnceTheFileIsThere) {
  Save(Song());
  const auto running = Spawn();
  ASSERT_GT(running, 0);
  const auto path = wav.getFullPathName().toStdString();
  const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(30);
  while (access(path.c_str(), F_OK) != 0 && std::chrono::steady_clock::now() < end)
    std::this_thread::sleep_for(std::chrono::microseconds(100));
  kill(running, SIGTERM);
  const int status = Wait(running);
  EXPECT_TRUE(WIFEXITED(status));
  EXPECT_EQ(WEXITSTATUS(status), 0);
}

TEST_F(RenderTest, WritesOverNothingButAFile) {
  Save(Song());
  ASSERT_TRUE(wav.getParentDirectory().createDirectory().wasOk());
  // As /dev/null would be, which root could replace.
  ASSERT_EQ(mkfifo(wav.getFullPathName().toRawUTF8(), 0600), 0);
  const auto run = Renders();
  EXPECT_EQ(run.code, 1);
  EXPECT_EQ(run.said, wav.getFullPathName() + " isn't a file.");
  struct stat is = {};
  EXPECT_EQ(stat(wav.getFullPathName().toRawUTF8(), &is), 0);
  EXPECT_TRUE(S_ISFIFO(is.st_mode));

  ASSERT_TRUE(wav.deleteFile());
  const auto real = home.getChildFile("real.wav");
  ASSERT_TRUE(real.replaceWithText("The last one"));
  const auto latest = home.getChildFile("latest.wav");
  ASSERT_TRUE(real.createSymbolicLink(latest, false));
  ASSERT_TRUE(latest.createSymbolicLink(wav, false));
  EXPECT_EQ(Renders().code, 0);
  EXPECT_TRUE(wav.isSymbolicLink());
  EXPECT_TRUE(latest.isSymbolicLink());
  EXPECT_GT(Read(real).getNumSamples(), 0);

  ASSERT_TRUE(wav.createSymbolicLink(latest, true));
  EXPECT_EQ(Renders().said, wav.getFullPathName() + " isn't a file.");
  EXPECT_TRUE(wav.isSymbolicLink());
}

TEST_F(RenderTest, StartsByItsNameWithPathsFromWhereItIs) {
  Save(Song());
  const auto named = home.getChildFile(juce::String::fromUTF8("Übung.mqstudio"));
  ASSERT_TRUE(song.moveFileTo(named));
  const auto studio = Runfile("STUDIO");
  const auto before = juce::File::getCurrentWorkingDirectory();
  const std::string path = std::getenv("PATH");
  setenv("PATH", (studio.getParentDirectory().getFullPathName().toStdString() + ":" + path).c_str(),
         1);
  ASSERT_TRUE(home.setAsCurrentWorkingDirectory());
  const auto run = Start({studio.getFileName(), "render", named.getFileName(), "-o", "out.wav"});
  ASSERT_TRUE(before.setAsCurrentWorkingDirectory());
  setenv("PATH", path.c_str(), 1);
  EXPECT_EQ(run.said, "");
  EXPECT_EQ(run.code, 0);
  EXPECT_GT(Read(home.getChildFile("out.wav")).getNumSamples(), 0);
}

TEST_F(RenderTest, WarnsOfWhatIsTooLoud) {
  auto project = Song();
  project.tracks.erase(project.tracks.begin());
  for (int id = 3; id < 7; ++id) {
    project.tracks.push_back(project.tracks[0]);  // Each is at a quarter.
    project.tracks.back().id = id;
  }
  Save(project);
  const auto run = Renders();
  EXPECT_EQ(run.code, 0);
  EXPECT_EQ(run.said, "Peak is 1.9 dB over full scale and will clip.");
}

TEST_F(RenderTest, SaysWhatIsWrongWithWhatItIsGiven) {
  const auto usage = Runs({"render"});
  EXPECT_EQ(usage.code, 2);
  EXPECT_TRUE(usage.said.startsWith("Usage:")) << usage.said;
  EXPECT_EQ(Runs({"render", song.getFullPathName(), wav.getFullPathName()}).code, 2);
  EXPECT_EQ(Runs({"render", "-o", wav.getFullPathName(), song.getFullPathName()}).code, 2);

  EXPECT_EQ(Renders().code, 1);  // There is no song.
  EXPECT_TRUE(Renders().said.contains("Song.mqstudio")) << Renders().said;

  auto nothing_placed = Song();
  for (auto& track : nothing_placed.tracks) track.places.clear();
  auto no_notes = Song();
  for (auto& track : no_notes.tracks) track.instrument = {}, track.clips[0].notes = {};
  for (const auto& empty : {nothing_placed, no_notes}) {
    Save(empty);
    const auto run = Renders();
    EXPECT_EQ(run.code, 1);
    EXPECT_EQ(run.said, "Nothing to render.");
  }
  auto muted = Song();
  for (auto& track : muted.tracks) track.mix.mute = true;
  Save(muted);
  EXPECT_EQ(Renders().said, "Nothing to render: everything is muted.");

  Save(Song());
  const auto folder = home.getChildFile("empty");
  ASSERT_TRUE(folder.createDirectory().wasOk());
  EXPECT_EQ(Runs({"render", song.getFullPathName(), "-o", folder.getFullPathName()}).said,
            folder.getFullPathName() + " isn't a file.");
  EXPECT_TRUE(folder.isDirectory());
}

}  // namespace
}  // namespace studio
