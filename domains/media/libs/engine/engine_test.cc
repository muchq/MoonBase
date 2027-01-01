#include "domains/media/libs/engine/engine.h"

#include <fcntl.h>
#include <gtest/gtest.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "domains/media/libs/engine/testing/faults.h"
#include "domains/media/libs/engine/testing/screen.h"
#include "domains/media/libs/engine/testing/wav.h"

namespace engine {
namespace {

using State = Engine::State;

constexpr int kNote = 60;
static_assert(kNote >= testing::kFaults);

juce::File Runfile(const char* variable) {
  return juce::File::getCurrentWorkingDirectory().getChildFile(std::getenv(variable));
}

juce::MemoryBlock At(float level) {
  juce::MemoryBlock settings;
  juce::MemoryOutputStream(settings, false).writeFloat(level);
  return settings;
}

// The engines that this test started.
std::vector<pid_t> Engines() {
  const auto name = Runfile("SILENT_ENGINE").getFileName();
  const auto mark = "ENGINE_TEST=" + std::string(std::getenv("ENGINE_TEST"));
  std::vector<pid_t> found;
  for (const auto& process : std::filesystem::directory_iterator("/proc")) {
    std::ifstream command(process.path() / "cmdline"), variables(process.path() / "environ");
    std::string word;
    if (!std::getline(command, word, '\0') || !juce::String(word).endsWith(name)) continue;
    while (std::getline(variables, word, '\0'))
      if (word == mark) found.push_back(std::stoi(process.path().filename()));
  }
  return found;
}

class EngineTest : public ::testing::Test {
 protected:
  void SetUp() override {
    setenv("ENGINE_TEST", std::to_string(getpid()).c_str(), 0);  // What it starts gets it too.
    juce::VST3PluginFormatHeadless format;
    juce::OwnedArray<juce::PluginDescription> found;
    format.findAllTypesForFile(found, Runfile("FAULTY").getFullPathName());
    ASSERT_EQ(found.size(), 1);
    plugin = *found[0];
    found.clear();
    format.findAllTypesForFile(found, Runfile("FAULTY_EFFECT").getFullPathName());
    ASSERT_EQ(found.size(), 1);
    effect = *found[0];
    found.clear();
    format.findAllTypesForFile(found, Runfile("MODULATOR").getFullPathName());
    ASSERT_EQ(found.size(), 1);
    modulator = *found[0];
    const auto pipe = ::testing::TempDir() + "keyboard" + std::to_string(getpid());
    setenv("KEYBOARD", pipe.c_str(), 1);
    unlink(pipe.c_str());
    ASSERT_EQ(mkfifo(pipe.c_str(), 0600), 0);
    keyboard = open(pipe.c_str(), O_RDWR);  // Both ways, so that it waits for nobody.
    ASSERT_GE(keyboard, 0);
    engine = Make();
  }

  static std::unique_ptr<Engine> Make(juce::RelativeTime patience = juce::RelativeTime::seconds(30),
                                      const juce::File& program = Runfile("SILENT_ENGINE"),
                                      const Choice& choice = {}) {
    return std::make_unique<Engine>(program, choice, patience);
  }

  // On the keyboard of any engine that this test starts.
  void Strike(const juce::MidiMessage& message) {
    ASSERT_EQ(write(keyboard, message.getRawData(), static_cast<size_t>(message.getRawDataSize())),
              message.getRawDataSize());
  }
  void StrikeOn(int note = kNote) { Strike(juce::MidiMessage::noteOn(1, note, juce::uint8{100})); }
  void StrikeOff(int note = kNote) { Strike(juce::MidiMessage::noteOff(1, note)); }
  // That one peak is this, which may be left from before.
  [[nodiscard]] bool Hears(float level, int seconds = 10) {
    return Until([&] { return std::abs(engine->TakePeak() - level) < 1e-4f; }, seconds);
  }
  // For a second. One peak of 0 may only mean that no block has played since the last.
  [[nodiscard]] bool Silent() {
    engine->TakePeak();
    return !Until([&] { return engine->TakePeak() > 0.0f; }, 1);
  }
  // Whether the track that listens has this level. What it is told is on its way, so more than
  // once.
  [[nodiscard]] bool KeyboardPlays(float level, int note = kNote) {
    for (int i = 0; i < 30; ++i) {
      StrikeOff(note);
      StrikeOn(note);
      if (Hears(level, 1)) return true;
    }
    return false;
  }
  [[nodiscard]] bool KeyboardIsOpen() {
    return Until(
        [&] { return !engine->devices().inputs.empty() && engine->devices().inputs[0].open; });
  }

  // Ticks until it is so.
  [[nodiscard]] bool Until(const std::function<bool()>& so, int seconds = 30) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    while (std::chrono::steady_clock::now() < end) {
      if (so()) return true;
      engine->Tick();
      std::this_thread::sleep_for(std::chrono::milliseconds(Engine::kTickMs));
    }
    return false;
  }
  void SetChain(int track, const Chain& chain) {
    chains[track] = chain;
    engine->SetChains(chains);
  }
  State StateOf(int track) const { return engine->tracks().at(track).state; }
  [[nodiscard]] bool Playing(int track) {
    return Until([&] { return StateOf(track) == State::kPlaying; });
  }
  void Press(int track, int note = kNote) {
    engine->Play(track, juce::MidiMessage::noteOn(1, note, juce::uint8{100}));
  }
  void LetGo(int track) { engine->Play(track, juce::MidiMessage::noteOff(1, kNote)); }
  // That a note there settles at this level. The first peak may be left over from an earlier note:
  // one of 0 means silence only if a block was played since the last.
  [[nodiscard]] bool Sounds(int track, float level) {
    Press(track);
    float peak = 0.0f;
    const bool settled =
        Until([&] { return std::abs((peak = engine->TakePeak()) - level) < 1e-4f; });
    EXPECT_TRUE(settled) << peak << " and not " << level;
    LetGo(track);
    return settled && Until([&] { return engine->TakePeak() == 0.0f; });
  }
  // Settings for a level, as the plug-in saves them.
  juce::MemoryBlock Saved(float level) { return Saved(plugin, level); }
  juce::MemoryBlock Half() { return Saved(effect, 0.5f); }  // Of an effect.
  static juce::MemoryBlock Saved(const juce::PluginDescription& of, float level,
                                 float late = 0.0f) {
    juce::VST3PluginFormatHeadless format;
    juce::String error;
    const auto made = format.createInstanceFromDescription(of, 48000, 480, error);
    EXPECT_NE(made, nullptr) << error;
    made->getParameters()[0]->setValue(level);
    if (late > 0) made->getParameters()[1]->setValue(late);
    juce::AudioBuffer<float> audio(2, 480);
    juce::MidiBuffer midi;
    made->prepareToPlay(48000, 480);
    made->processBlock(audio, midi);
    juce::MemoryBlock settings;
    made->getStateInformation(settings);
    return settings;
  }

  void TearDown() override {
    engine.reset();
    close(keyboard);
  }

  const juce::ScopedJuceInitialiser_GUI juce_;
  int keyboard = -1;
  juce::PluginDescription plugin, effect, modulator;
  std::unique_ptr<Engine> engine;
  Chains chains;
};

TEST_F(EngineTest, PlaysAPluginWithItsSettings) {
  engine->Set(1, plugin, Saved(0.5f));
  EXPECT_EQ(StateOf(1), State::kLoading);
  ASSERT_TRUE(Playing(1));
  EXPECT_TRUE(Sounds(1, 0.5f));
}

TEST_F(EngineTest, TheKeyboardPlaysOnlyTheTrackThatListens) {
  engine->Set(1, plugin, Saved(0.5f));
  engine->Set(2, plugin, Saved(0.2f));
  ASSERT_TRUE(Playing(1) && Playing(2) && KeyboardIsOpen());
  StrikeOn();
  EXPECT_TRUE(Silent());
  StrikeOff();

  engine->Listen(1);
  EXPECT_TRUE(KeyboardPlays(0.5f));
  engine->Listen(2);  // With the key still down.
  EXPECT_TRUE(Until([&] { return Silent(); }));
  EXPECT_TRUE(KeyboardPlays(0.2f, kNote + 1));
}

TEST_F(EngineTest, SaysThatAKeyboardIsPlayedThoughNothingIsThereToHear) {
  ASSERT_TRUE(Until([&] { return !engine->devices().inputs.empty(); }));
  EXPECT_FALSE(engine->TakeReceived());
  StrikeOn();
  EXPECT_TRUE(Until([&] { return engine->TakeReceived(); }, 10));
  EXPECT_FALSE(engine->TakeReceived());
}

TEST_F(EngineTest, SaysHowMuchOfTheTimeItTakes) {
  engine->Set(1, plugin, {});
  ASSERT_TRUE(Playing(1));
  EXPECT_TRUE(Until([&] { return engine->TakeLoad() > 0.0f; }, 10));
  EXPECT_TRUE(Until([&] { return engine->TakeLoad() < 0.9f; }, 10));
  Press(1, testing::kFallsBehind);
  EXPECT_TRUE(Until([&] { return engine->TakeLoad() > 0.9f; }, 10));
  engine->Remove(1);
  EXPECT_TRUE(Until([&] { return engine->TakeLoad() < 0.5f; }, 10));
}

TEST_F(EngineTest, SaysBothWhileAPluginTakesLongToLoad) {
  engine->Set(1, plugin, {});
  ASSERT_TRUE(Playing(1) && KeyboardIsOpen());
  engine->Set(2, plugin, Saved(testing::kSlowLevel));
  std::this_thread::sleep_for(std::chrono::milliseconds(500));
  engine->TakeLoad();
  StrikeOn();
  EXPECT_TRUE(Until([&] { return engine->TakeReceived(); }, 1));
  EXPECT_EQ(StateOf(2), State::kLoading);
  // More than once, so it isn't what was left there.
  for (int i = 0; i < 2; ++i) EXPECT_TRUE(Until([&] { return engine->TakeLoad() > 0.0f; }, 10));
  EXPECT_EQ(StateOf(2), State::kLoading);
  EXPECT_TRUE(Playing(2));
}

TEST_F(EngineTest, ATrackListensBeforeAndAfterItsPluginIsReplaced) {
  engine->Listen(1);
  for (const float level : {0.5f, 0.2f}) {
    engine->Set(1, plugin, Saved(level));
    ASSERT_TRUE(Playing(1) && KeyboardIsOpen());
    EXPECT_TRUE(KeyboardPlays(level));
    StrikeOff();
  }
}

TEST_F(EngineTest, PlaysOnFromTheKeyboardThroughTheChosenOutputAfterACrash) {
  engine->Choose({"Headphones", 256, {}});
  engine->Set(1, plugin, Saved(0.5f));
  engine->Set(2, plugin, Saved(0.2f));
  engine->Listen(1);
  ASSERT_TRUE(Playing(1) && Playing(2));
  ASSERT_TRUE(Until([&] { return engine->devices().playing == "Headphones"; }));
  Press(2, testing::kAborts);
  ASSERT_TRUE(Until([&] { return StateOf(2) == State::kCrashed; }));
  EXPECT_EQ(engine->devices(), Devices{});  // Those have gone with it.
  ASSERT_TRUE(Playing(1) && KeyboardIsOpen());
  EXPECT_EQ(engine->devices().playing, "Headphones");
  EXPECT_EQ(engine->devices().buffer, 256);
  EXPECT_TRUE(KeyboardPlays(0.5f));
}

TEST_F(EngineTest, SaysWhatThereIsAndTakesAChoice) {
  Devices expected{{"Speakers", "Headphones", "Headset"},
                   "Speakers",
                   48000,
                   480,
                   {256, 480},
                   {{"Keyboard", true, 1, 1}}};
  EXPECT_TRUE(Until([&] { return engine->devices() == expected; }));
  engine->Choose({"Headphones", 256, {"Keyboard"}});
  expected.playing = "Headphones";
  expected.buffer = 256;
  expected.buffers = {256};
  expected.inputs = {{"Keyboard", false, 1, 0}};
  EXPECT_TRUE(Until([&] { return engine->devices() == expected; }));
}

TEST_F(EngineTest, OpensNothingButWhatWasChosenBeforeItBegan) {
  engine = Make(juce::RelativeTime::seconds(30), Runfile("SILENT_ENGINE"),
                {"Headphones", 0, {"Keyboard"}});
  juce::StringArray played;
  engine->on_change = [&] { played.addIfNotAlreadyThere(engine->devices().playing); };
  ASSERT_TRUE(Until([&] { return !engine->devices().inputs.empty(); }));
  EXPECT_EQ(played, juce::StringArray("Headphones"));
  EXPECT_EQ(engine->devices().inputs, (std::vector<Input>{{"Keyboard", false, 1, 0}}));
}

TEST_F(EngineTest, TurningAKeyboardOffLeavesTheSoundAlone) {
  engine->Set(1, plugin, Saved(0.5f));
  ASSERT_TRUE(Playing(1) && KeyboardIsOpen());
  Press(1);
  ASSERT_TRUE(Hears(0.5f));
  engine->Choose({{}, 0, {"Keyboard"}});
  ASSERT_TRUE(Until([&] { return !engine->devices().inputs[0].on; }));
  engine->TakePeak();        // From before.
  EXPECT_TRUE(Hears(0.5f));  // Opening an output again would have ended the note.
}

TEST_F(EngineTest, PlaysOnThroughAnotherOutputWhenOneIsPulledOutUnannounced) {
  engine->Set(1, plugin, Saved(0.5f));
  engine->Choose({"Headset", 0, {}});
  ASSERT_TRUE(Playing(1));
  ASSERT_TRUE(Until([&] { return engine->devices().playing == "Headset"; }));
  ASSERT_TRUE(Until([&] { return engine->devices().playing == "Speakers"; }));
  EXPECT_TRUE(Sounds(1, 0.5f));
  engine->Choose(engine->choice());  // As the player does once it is back.
  EXPECT_TRUE(Until([&] { return engine->devices().playing == "Headset"; }));
}

TEST_F(EngineTest, ListeningToTheSameTrackAgainLeavesWhatIsHeld) {
  engine->Set(1, plugin, Saved(0.5f));
  ASSERT_TRUE(Playing(1) && KeyboardIsOpen());
  engine->Listen(1);
  ASSERT_TRUE(KeyboardPlays(0.5f));
  engine->Listen(1);
  juce::Thread::sleep(500);
  engine->TakePeak();  // From before.
  EXPECT_TRUE(Hears(0.5f, 1));
}

TEST_F(EngineTest, AnotherTrackListensAtOnceWhileOthersLoad) {
  engine->Set(1, plugin, Saved(0.5f));
  ASSERT_TRUE(Playing(1) && KeyboardIsOpen());
  for (const int track : {2, 3, 4, 5}) engine->Set(track, plugin, Saved(testing::kSlowLevel));
  engine->Listen(1);
  EXPECT_TRUE(KeyboardPlays(0.5f));
  EXPECT_EQ(StateOf(5), State::kLoading);
}

// Whatever there are here, or none.
TEST_F(EngineTest, RunsWithTheSystemsDevices) {
  engine = Make(juce::RelativeTime::seconds(30), Runfile("HELPER"));
  engine->Set(1, plugin, Saved(0.5f));
  ASSERT_TRUE(Playing(1));
  engine->Choose({"Nothing", 256, {"Nobody"}});
  EXPECT_FALSE(Until([&] { return StateOf(1) != State::kPlaying; }, 1));
  EXPECT_FALSE(engine->stopped());
}

struct Case {
  testing::Fault fault;
  State state;
};
class FaultTest : public EngineTest, public ::testing::WithParamInterface<Case> {};

TEST_P(FaultTest, IsTurnedOffAndLosesNothingAndTheRestPlayOn) {
  const bool waits = GetParam().fault == testing::kHangsWhenAsked;
  engine = Make(juce::RelativeTime::seconds(waits ? 2 : 30));
  engine->Set(1, plugin, Saved(0.5f));
  engine->Set(2, plugin, Saved(0.2f));
  engine->Set(3, plugin, Saved(1.0f));
  for (const int track : {1, 2, 3}) ASSERT_TRUE(Playing(track));
  const auto settings = engine->tracks().at(2).settings;

  Press(2, GetParam().fault);
  ASSERT_TRUE(Until([&] { return StateOf(2) != State::kPlaying; }));
  EXPECT_EQ(StateOf(2), GetParam().state);
  EXPECT_EQ(engine->tracks().at(2).settings, settings);
  ASSERT_TRUE(Playing(1));
  ASSERT_TRUE(Playing(3));
  EXPECT_TRUE(Sounds(1, 0.5f));
  EXPECT_TRUE(Sounds(3, 1.0f));
  EXPECT_EQ(StateOf(2), GetParam().state);  // Off until it is asked for.

  engine->TurnOn(2);
  ASSERT_TRUE(Playing(2));
  EXPECT_TRUE(Sounds(2, 0.2f));
}

INSTANTIATE_TEST_SUITE_P(Faults, FaultTest,
                         ::testing::Values(Case{testing::kAborts, State::kCrashed},
                                           Case{testing::kOverflowsTheStack, State::kCrashed},
                                           Case{testing::kExits, State::kCrashed},
                                           Case{testing::kHangs, State::kHung},
                                           Case{testing::kAbortsWhenAsked, State::kCrashed},
                                           Case{testing::kExitsWhenAsked, State::kCrashed},
                                           Case{testing::kHangsWhenAsked, State::kHung}));

TEST_F(EngineTest, KeepsWhatAPluginChangedInItselfThroughAnothersCrash) {
  engine->Set(1, plugin, Saved(0.5f));
  engine->Set(2, plugin, {});
  ASSERT_TRUE(Playing(1) && Playing(2));
  const auto before = engine->tracks().at(1).settings;
  Press(1, testing::kTurnsUp);
  ASSERT_TRUE(Until([&] { return engine->tracks().at(1).settings != before; }));
  Press(2, testing::kAborts);
  ASSERT_TRUE(Until([&] { return StateOf(2) == State::kCrashed; }));
  ASSERT_TRUE(Playing(1));
  EXPECT_TRUE(Sounds(1, 0.75f));
}

TEST_F(EngineTest, HearsWhatItSaidJustBeforeItCrashed) {
  engine->Set(1, plugin, Saved(0.5f));
  ASSERT_TRUE(Playing(1));
  Press(1, testing::kTurnsUp);
  std::this_thread::sleep_for(std::chrono::seconds(2));  // It has said it, unheard.
  Press(1, testing::kAborts);
  while (!Engines().empty()) std::this_thread::sleep_for(std::chrono::milliseconds(20));
  engine->Tick();
  ASSERT_EQ(StateOf(1), State::kCrashed);
  engine->TurnOn(1);
  ASSERT_TRUE(Playing(1));
  EXPECT_TRUE(Sounds(1, 0.75f));
}

// Its knob may move before the part of it that is saved does.
TEST_F(EngineTest, AsksAgainInCaseItAskedTooSoon) {
  engine->Set(1, plugin, Saved(0.5f));
  ASSERT_TRUE(Playing(1));
  Press(1, testing::kTurnsUpLate);
  const auto late = Saved(0.75f);
  EXPECT_TRUE(Until([&] { return engine->tracks().at(1).settings == late; }));
}

TEST_F(EngineTest, SaysNothingWhenThePluginOnlyThinksItChanged) {
  engine->Set(1, plugin, Saved(0.5f));
  ASSERT_TRUE(Playing(1));
  int changes = 0;
  engine->on_change = [&] { ++changes; };
  Press(1, testing::kFidgets);
  EXPECT_FALSE(Until([&] { return changes > 0; }, 1));
}

// A busy track 1 would look guilty: it is nearly always running.
TEST_F(EngineTest, BlamesTheOneThatWasAskedSomethingBeforeOneThatPlayed) {
  engine->Set(1, plugin, Saved(0.5f));
  engine->Set(2, plugin, Saved(1.0f));
  ASSERT_TRUE(Playing(1) && Playing(2));
  Press(1, testing::kFallsBehind);
  Press(2, testing::kExitsWhenAsked);
  ASSERT_TRUE(Until([&] { return StateOf(1) != State::kPlaying; }));
  EXPECT_EQ(StateOf(1), State::kLoading);
  EXPECT_EQ(StateOf(2), State::kCrashed);
}

TEST_F(EngineTest, OneThatIsSlowHasNotHung) {
  engine->Set(1, plugin, Saved(0.5f));
  ASSERT_TRUE(Playing(1));
  Press(1, testing::kFallsBehind);
  engine->Set(2, plugin, Saved(testing::kSlowLevel));
  EXPECT_FALSE(Until([&] { return StateOf(1) != State::kPlaying; }, 4));
  EXPECT_EQ(StateOf(2), State::kPlaying);
}

TEST_F(EngineTest, NothingToDoIsNotHanging) {
  engine = Make(juce::RelativeTime::seconds(1));
  ASSERT_TRUE(Until([] { return Engines().size() == 1; }));  // It takes a moment to be there.
  const auto before = Engines();
  ASSERT_EQ(before.size(), 1u);
  EXPECT_FALSE(Until([&] { return Engines() != before; }, 3));
}

TEST_F(EngineTest, OneThatHangsOnItsTimerHoldsUpTheRestOnlyForAWhile) {
  engine = Make(juce::RelativeTime::seconds(2));
  engine->Set(1, plugin, Saved(0.5f));
  ASSERT_TRUE(Playing(1));
  Press(1, testing::kHangsOnItsTimer);
  ASSERT_TRUE(Until([&] { return StateOf(1) != State::kPlaying; }));
  EXPECT_EQ(StateOf(1), State::kHung);
  engine->Set(2, plugin, Saved(1.0f));
  ASSERT_TRUE(Playing(2));
}

TEST_F(EngineTest, BlamesTheOneWhoseCodeCrashedWhateverCalledIt) {
  // Another plug-in, as far as anyone can tell.
  const auto copy = juce::File(::testing::TempDir() + "elsewhere/Faulty.vst3");
  ASSERT_TRUE(juce::File(plugin.fileOrIdentifier).copyDirectoryTo(copy));
  auto other = plugin;
  other.fileOrIdentifier = copy.getFullPathName();
  engine->Set(1, plugin, Saved(0.5f));
  engine->Set(2, other, Saved(1.0f));
  ASSERT_TRUE(Playing(1) && Playing(2));
  Press(2, testing::kAbortsOnAThreadOfItsOwn);
  ASSERT_TRUE(Until([&] { return StateOf(2) != State::kPlaying; }));
  EXPECT_EQ(StateOf(2), State::kCrashed);
  EXPECT_EQ(StateOf(1), State::kLoading);
  ASSERT_TRUE(Playing(1));
}

TEST_F(EngineTest, BlamesTheOneThatCrashesOnAThreadOfItsOwnAsItLoads) {
  engine->Set(1, plugin, Saved(testing::kDeadlyThreadLevel));
  ASSERT_TRUE(Until([&] { return StateOf(1) == State::kCrashed; }));
  EXPECT_FALSE(engine->stopped());
}

// ------------------------------------------------------------------ Its latest settings

TEST_F(EngineTest, OneThatOnlySavesTheSameOtherwiseHasNotChanged) {
  const auto settings = Saved(testing::kRewritesLevel);
  engine->Set(1, plugin, settings);
  ASSERT_TRUE(Playing(1));
  bool fetched = false;
  engine->Fetch([&] { fetched = true; });
  ASSERT_TRUE(Until([&] { return fetched; }));
  EXPECT_EQ(engine->tracks().at(1).settings, settings);
  Press(1, testing::kTurnsUp);
  EXPECT_TRUE(Until([&] { return engine->tracks().at(1).settings != settings; }));
}

TEST_F(EngineTest, FetchesWhatThePluginNeverSaidHadChanged) {
  engine->Set(1, plugin, Saved(0.5f));
  ASSERT_TRUE(Playing(1));
  Press(1, testing::kTurnsQuietly);
  const auto quiet = Saved(0.75f);
  EXPECT_FALSE(Until([&] { return engine->tracks().at(1).settings == quiet; }, 1));
  bool fetched = false;
  engine->Fetch([&] {
    fetched = true;
    EXPECT_EQ(engine->tracks().at(1).settings, quiet);
  });
  EXPECT_FALSE(fetched);
  EXPECT_TRUE(Until([&] { return fetched; }));
}

TEST_F(EngineTest, FetchingWaitsForOneThatIsSlowToSave) {
  engine->Set(1, plugin, Saved(0.5f));
  ASSERT_TRUE(Playing(1));
  Press(1, testing::kTurnsQuietly);
  std::this_thread::sleep_for(std::chrono::milliseconds(500));
  Press(1, testing::kSlowWhenAsked);
  std::this_thread::sleep_for(std::chrono::milliseconds(500));  // It means it by now.
  bool fetched = false;
  engine->Fetch([&] {
    fetched = true;
    EXPECT_EQ(engine->tracks().at(1).settings, Saved(0.75f));
  });
  EXPECT_TRUE(Until([&] { return fetched; }));
}

// So that the app can close while one loads.
TEST_F(EngineTest, FetchingOneDoesNotWaitForTheRest) {
  engine->Set(1, plugin, Saved(0.5f));
  engine->Set(2, plugin, Saved(0.5f));
  ASSERT_TRUE(Playing(1) && Playing(2));
  Press(2, testing::kSlowWhenAsked);
  std::this_thread::sleep_for(std::chrono::seconds(7));  // It has been asked twice, as it said so.
  Press(1, testing::kTurnsQuietly);
  std::this_thread::sleep_for(std::chrono::milliseconds(500));
  bool fetched = false;
  engine->Fetch([&] { fetched = true; }, {1});
  EXPECT_TRUE(Until([&] { return fetched; }, 2));
  EXPECT_EQ(engine->tracks().at(1).settings, Saved(0.75f));
}

TEST_F(EngineTest, FetchingDoesNotWaitWhileNoneHasPlayed) {
  engine->Set(1, plugin, Saved(testing::kSlowLevel));
  bool fetched = false;
  engine->Fetch([&] { fetched = true; });
  EXPECT_TRUE(Until([&] { return fetched; }, 1));
  EXPECT_EQ(StateOf(1), State::kLoading);
}

TEST_F(EngineTest, SaysWhoseSettingsChangedAndNothingElse) {
  engine->Set(1, plugin, Saved(0.5f));
  engine->Set(2, plugin, Saved(0.5f));
  ASSERT_TRUE(Playing(1) && Playing(2));
  int changes = 0, heard = 0;
  engine->on_change = [&] { ++changes; };
  engine->on_settings = [&](int track, bool, int) { heard = track; };
  Press(2, testing::kTurnsUp);
  EXPECT_TRUE(Until([&] { return heard != 0; }));
  EXPECT_EQ(heard, 2);
  EXPECT_EQ(changes, 0);
}

class TurnTest : public EngineTest {
 protected:
  void SetUp() override {
    EngineTest::SetUp();
    Watch();
    engine->Set(1, plugin, Saved(0.25f));
    ASSERT_TRUE(Playing(1));
  }
  void Watch() {
    engine->on_settings = [this](int track, bool, int turn) { heard.emplace_back(track, turn); };
  }
  // The turn of its next settings, whichever those are, once they are these.
  int TurnTo(float level) {
    heard.clear();
    EXPECT_TRUE(Until([&] { return engine->tracks().at(1).settings == Saved(level); }));
    return heard.empty() ? -1 : heard.back().second;
  }

  std::vector<std::pair<int, int>> heard;
};

TEST_F(TurnTest, SaysWhichTurnOfThePlayersChangedThem) {
  Press(1, testing::kTurnsUp);
  const int up = TurnTo(0.75f);
  EXPECT_GT(up, 0);
  Press(1, testing::kTurnsDown);
  const int down = TurnTo(0.5f);
  EXPECT_GT(down, 0);
  // The numbers of one are never those of another, nor of itself once it is loaded again.
  engine->Set(1, plugin, Saved(0.25f));
  ASSERT_TRUE(Playing(1));
  Press(1, testing::kTurnsUp);
  const int again = TurnTo(0.75f);
  EXPECT_GT(again, 0);
  EXPECT_NE(again, up);
  EXPECT_NE(again, down);
}

TEST_F(TurnTest, ADragIsOneTurn) {
  Press(1, testing::kDrags);
  TurnTo(0.5f);
  EXPECT_GT(heard.size(), 1u);
  for (const auto& each : heard) EXPECT_EQ(each, heard[0]);
  EXPECT_GT(heard[0].second, 0);
}

// It takes hold of that by itself, and lets go.
TEST_F(TurnTest, ADragGoesOnAsThePluginChangesItsProgram) {
  Press(1, testing::kDrags);
  ASSERT_TRUE(Until([&] { return !heard.empty(); }));
  const auto first = heard[0];
  Press(1, testing::kChangesProgram);
  TurnTo(0.5f);
  EXPECT_GT(heard.size(), 1u);
  for (const auto& each : heard) EXPECT_EQ(each, first);
  EXPECT_GT(first.second, 0);
}

TEST_F(TurnTest, WhatAPluginDoesByItselfIsNone) {
  Press(1, testing::kTurnsItself);
  EXPECT_EQ(TurnTo(0.5f), 0);
}

TEST_F(TurnTest, RestoresSettingsAsItPlays) {
  Press(1);
  ASSERT_TRUE(Hears(0.25f));
  engine->Restore(1, Saved(0.5f));
  EXPECT_EQ(engine->tracks().at(1).settings, Saved(0.5f));
  EXPECT_EQ(StateOf(1), State::kPlaying);
  EXPECT_TRUE(Hears(0.5f));  // The same note, which loading it would have ended.
  EXPECT_FALSE(Until([&] { return !heard.empty(); }, 1));  // That is no news.
  // It was the last thing that it was told, so what it says after that is news.
  Press(1, testing::kTurnsUp);
  EXPECT_GT(TurnTo(0.75f), 0);
}

TEST_F(TurnTest, WhatItStillHadToSayAsItWasRestoredIsNoNews) {
  Press(1, testing::kTurnsUp);
  std::this_thread::sleep_for(std::chrono::milliseconds(500));  // It has said it, unheard.
  engine->Restore(1, Saved(0.5f));
  EXPECT_FALSE(Until([&] { return !heard.empty(); }, 1));
  EXPECT_EQ(engine->tracks().at(1).settings, Saved(0.5f));
}

TEST_F(TurnTest, RestoresOneThatIsStillLoading) {
  engine->Set(1, plugin, Saved(testing::kSlowLevel));
  engine->Restore(1, Saved(0.5f));
  ASSERT_TRUE(Playing(1));
  EXPECT_TRUE(Sounds(1, 0.5f));
}

TEST_F(TurnTest, OneThatIsOffIsTurnedOnWithWhatWasRestored) {
  Press(1, testing::kAborts);
  ASSERT_TRUE(Until([&] { return StateOf(1) == State::kCrashed; }));
  engine->Restore(1, Saved(0.5f));
  EXPECT_EQ(StateOf(1), State::kCrashed);
  engine->TurnOn(1);
  ASSERT_TRUE(Playing(1));
  EXPECT_TRUE(Sounds(1, 0.5f));
  heard.clear();
  Press(1, testing::kTurnsUp);
  EXPECT_GT(TurnTo(0.75f), 0);
}

TEST_F(TurnTest, OneThatCrashesAsItIsRestoredIsToBlame) {
  engine->Set(2, plugin, Saved(1.0f));
  ASSERT_TRUE(Playing(2));
  engine->Restore(1, Saved(testing::kDeadlyLevel));
  ASSERT_TRUE(Until([&] { return StateOf(1) != State::kPlaying; }));
  EXPECT_EQ(StateOf(1), State::kCrashed);
  ASSERT_TRUE(Playing(2));
}

TEST_F(EngineTest, FetchingEndsWhateverHappens) {
  int fetched = 0;
  const auto fetch = [&] { engine->Fetch([&] { ++fetched; }); };
  engine = Make(juce::RelativeTime::seconds(2));
  engine->Set(1, plugin, Saved(0.5f));
  ASSERT_TRUE(Playing(1));
  Press(1, testing::kHangsWhenAsked);
  std::this_thread::sleep_for(std::chrono::milliseconds(500));  // It means it by now.
  fetch();
  EXPECT_TRUE(Until([&] { return fetched == 1; }));
  EXPECT_EQ(StateOf(1), State::kHung);
  engine = Make();
  engine->Set(1, plugin, Saved(0.5f));
  ASSERT_TRUE(Playing(1));
  Press(1, testing::kAbortsWhenAsked);
  fetch();
  EXPECT_TRUE(Until([&] { return fetched == 2; }));
  engine = Make({}, juce::File("/nonexistent/engine"));
  fetch();
  EXPECT_TRUE(Until([&] { return fetched == 3; }, 1));
}

// ------------------------------------------------------------------ Its window

class WindowTest : public EngineTest {
 protected:
  // Whether its window has been on the screen since its settings were these.
  [[nodiscard]] bool Seen(int track) {
    const auto seen = Saved(testing::kSeenLevel);
    return Until([&] {
      if (!asking) engine->Fetch([this] { asking = false; });
      asking = true;
      return engine->tracks().at(track).settings == seen;
    });
  }

  testing::Screen screen;
  bool asking = false;
};

TEST_F(WindowTest, OneThatFailsAsItGoesIsNotTheFaultOfOneWithAWindow) {
  for (const auto fault : {testing::kAbortsAsItGoes, testing::kHangsAsItGoes}) {
    engine = Make(juce::RelativeTime::seconds(2));
    engine->Set(1, plugin, Saved(0.5f));
    engine->Set(2, plugin, Saved(1.0f));
    ASSERT_TRUE(Playing(1) && Playing(2));
    engine->Show(2);
    ASSERT_TRUE(Until([&] { return screen.Shows("Faulty"); }));
    Press(1, fault);
    std::this_thread::sleep_for(std::chrono::milliseconds(500));  // It means it by now.
    engine->Remove(1);
    ASSERT_TRUE(Until([&] { return StateOf(2) != State::kPlaying; }));
    EXPECT_EQ(StateOf(2), State::kLoading) << fault;
    EXPECT_TRUE(Playing(2));
  }
}

TEST_F(WindowTest, ClosesAndOpensAgainOrGoesWithThePlugin) {
  engine->Set(1, plugin, Saved(0.5f));
  ASSERT_TRUE(Playing(1));
  for (int i = 0; i < 2; ++i) {
    engine->Show(1);
    EXPECT_TRUE(Until([&] { return screen.Shows("Faulty"); }));
    // More than once, as one that is still being made doesn't notice.
    EXPECT_TRUE(Until([&] {
      screen.Close("Faulty");
      return !screen.Shows("Faulty");
    }));
  }
  engine->Show(1);
  EXPECT_TRUE(Until([&] { return screen.Shows("Faulty"); }));
  engine->Remove(1);
  EXPECT_TRUE(Until([&] { return !screen.Shows("Faulty"); }));
}

TEST_F(WindowTest, MayCloseAsThePluginGoes) {
  engine->Set(1, plugin, Saved(0.5f));
  engine->Set(2, plugin, Saved(1.0f));
  ASSERT_TRUE(Playing(1) && Playing(2));
  engine->Show(1);
  ASSERT_TRUE(Until([&] { return screen.Shows("Faulty"); }));
  // It looks at the screen between the two, with the rest waiting behind the second.
  for (const int slow : {3, 4}) engine->Set(slow, plugin, Saved(testing::kSlowLevel));
  EXPECT_FALSE(Until([] { return false; }, 1));
  screen.Close("Faulty");

  engine->Remove(1);
  ASSERT_TRUE(
      Until([&] { return StateOf(4) == State::kPlaying || StateOf(2) != State::kPlaying; }));
  EXPECT_FALSE(Until([&] { return StateOf(2) != State::kPlaying; }, 1));
  EXPECT_FALSE(screen.Shows("Faulty"));
}

TEST_F(WindowTest, AMistakeWithTheScreenEndsNothing) {
  engine->Set(1, plugin, Saved(0.5f));
  ASSERT_TRUE(Playing(1));
  engine->Show(1);
  ASSERT_TRUE(Until([&] { return screen.Shows("Faulty"); }));
  Press(1, testing::kUpsetsTheScreen);
  EXPECT_FALSE(Until([&] { return StateOf(1) != State::kPlaying; }, 1));
}

TEST_F(WindowTest, OpensOnlyWhenAsked) {
  engine->Set(1, plugin, Saved(0.5f));
  ASSERT_TRUE(Playing(1));
  EXPECT_FALSE(Until([] { return false; }, 1));
  EXPECT_TRUE(Sounds(1, 0.5f));
  engine->Show(1);
  EXPECT_TRUE(Seen(1));
  engine->Show(1);                      // To the front.
  engine->Set(1, plugin, Saved(1.0f));  // It goes with the plug-in.
  ASSERT_TRUE(Playing(1));
  EXPECT_TRUE(Sounds(1, 1.0f));
}

TEST_F(WindowTest, APresetChosenInItsWindowIsATurn) {
  int turn = -1;
  engine->on_settings = [&](int, bool, int its) { turn = its; };
  engine->Set(1, plugin, Saved(0.5f));
  ASSERT_TRUE(Playing(1));
  Press(1, testing::kChangesProgram);
  const auto preset = Saved(0.75f);
  ASSERT_TRUE(Until([&] { return engine->tracks().at(1).settings == preset; }));
  EXPECT_EQ(turn, 0);  // It was by MIDI or so.
  engine->Show(1);
  EXPECT_TRUE(Seen(1));
  EXPECT_EQ(turn, 0);
  EXPECT_FALSE(Until([] { return false; }, 1));
  Press(1, testing::kChangesProgram);
  ASSERT_TRUE(Until([&] { return engine->tracks().at(1).settings == preset; }));
  EXPECT_GT(turn, 0);
}

TEST_F(WindowTest, WhatItSaysAsItSettlesIsNoTurn) {
  std::vector<int> turns;
  engine->on_settings = [&](int, bool, int turn) { turns.push_back(turn); };
  engine->Set(1, plugin, Saved(testing::kRestlessLevel));
  ASSERT_TRUE(Playing(1));
  engine->Show(1);
  ASSERT_TRUE(Until([&] { return !turns.empty(); }));
  EXPECT_FALSE(Until([] { return false; }, 1));
  const auto opened = turns.size();
  engine->Restore(1, Saved(testing::kRestlessLevel));
  const auto rested = Saved(testing::kRestedLevel);
  ASSERT_TRUE(Until([&] { return engine->tracks().at(1).settings == rested; }));
  EXPECT_GT(turns.size(), opened);
  EXPECT_EQ(turns, std::vector<int>(turns.size(), 0));
}

TEST_F(WindowTest, NoKnobIsHeldOnceItHasClosed) {
  engine->Set(1, plugin, Saved(0.25f));
  ASSERT_TRUE(Playing(1));
  engine->Show(1);
  ASSERT_TRUE(Until([&] { return screen.Shows("Faulty"); }));
  Press(1, testing::kHolds);
  EXPECT_FALSE(Until([] { return false; }, 1));
  ASSERT_TRUE(Until([&] {
    screen.Close("Faulty");
    return !screen.Shows("Faulty");
  }));
  int turn = -1;
  engine->on_settings = [&](int, bool, int its) { turn = its; };
  Press(1, testing::kTurnsItself);
  const auto itself = Saved(0.5f);
  ASSERT_TRUE(Until([&] { return engine->tracks().at(1).settings == itself; }));
  EXPECT_EQ(turn, 0);
}

// A preset is one while the song plays too, if it changes anything but what a curve does.
TEST_F(WindowTest, WhatChangesInItsWindowIsATurnUnlessACurveMovesThat) {
  for (const auto& [name, is_turn] : {std::pair{"Program", true}, std::pair{"Level", false}}) {
    engine = Make();
    engine->Set(1, plugin, Saved(0.25f));
    ASSERT_TRUE(Playing(1));
    const auto& parameters = engine->tracks().at(1).parameters;
    const auto curved = std::ranges::find(parameters, name, &Parameter::name);
    ASSERT_NE(curved, parameters.end());
    Curve curve;
    for (int i = 0; i < 400; ++i) curve.push_back({i * 60, i % 2 == 0 ? 0.0f : 1.0f});
    engine->SetCurves(1, {.parameters = {{curved->id, curve}}});
    engine->Show(1);
    ASSERT_TRUE(Until([&] { return screen.Shows("Faulty"); }));
    engine->PlaySong(0);
    EXPECT_FALSE(Until([] { return false; }, 1));
    std::vector<int> turns;
    engine->on_settings = [&](int, bool, int turn) { turns.push_back(turn); };
    Press(1, testing::kTurnsItself);
    ASSERT_TRUE(Until([&] { return !turns.empty(); }));
    EXPECT_EQ(turns[0] > 0, is_turn) << name;
  }
}

class TypingTest : public WindowTest {
 protected:
  // With its window in front.
  void SetUp() override {
    WindowTest::SetUp();
    Listen();
    engine->Set(1, plugin, Saved(0.5f));
    ASSERT_TRUE(Playing(1));
    engine->Show(1);
    ASSERT_TRUE(Until([&] { return screen.Shows("Faulty"); }));
    Settle();
  }
  // It has the focus a moment after it is on the screen.
  void Settle() {
    heard.clear();
    ASSERT_TRUE(Until([&] {
      Type("m");
      return !heard.empty();
    }));
    Type("q");  // After every other.
    ASSERT_TRUE(Until([&] {
      return std::ranges::count(heard, juce::String("q")) > 0 && heard.back().isEmpty();
    }));
    heard.clear();
  }
  void Type(const char* key) {
    screen.Hold(key, true);
    screen.Hold(key, false);
  }
  void Listen() {
    engine->on_keys = [this](const juce::String& held) { heard.push_back(held); };
  }
  [[nodiscard]] bool Hears(const juce::String& held) {
    return Until([&] { return !heard.empty() && heard.back() == held; }, 5);
  }

  std::vector<juce::String> heard;
};

TEST_F(TypingTest, SaysWhatIsHeldInTheWindowOfAPlugin) {
  screen.Hold("a", true);
  EXPECT_TRUE(Hears("a"));
  screen.Hold("semicolon", true);
  EXPECT_TRUE(Hears("a;"));
  screen.Hold("a", false);
  EXPECT_TRUE(Hears(";"));
  screen.Hold("semicolon", false);
  EXPECT_TRUE(Hears(""));
  screen.Hold("space", true);
  EXPECT_TRUE(Hears(" "));
  screen.Hold("space", false);
  EXPECT_TRUE(Hears(""));
  EXPECT_EQ(heard.size(), 6u);
}

TEST_F(TypingTest, AShortcutIsNotAmongThem) {
  screen.Hold("Control_L", true);
  screen.Hold("s", true);
  screen.Hold("Control_L", false);  // Before the other, as anyone may.
  screen.Hold("s", false);
  screen.Hold("d", true);
  EXPECT_TRUE(Hears("d"));
  screen.Hold("d", false);
  EXPECT_TRUE(Hears(""));
  EXPECT_EQ(heard.size(), 2u);
}

// From then on it has the keys, so nobody says that this one came up.
TEST_F(TypingTest, ANoteThatIsHeldAsThePluginTakesTheFocusEnds) {
  screen.Hold("a", true);
  EXPECT_TRUE(Hears("a"));
  screen.ClickInto("Faulty", 50, 50);
  EXPECT_FALSE(Until([&] { return heard.back().isEmpty(); }, 1));  // It is still held.
  screen.Hold("a", false);
  EXPECT_TRUE(Hears(""));
}

TEST_F(TypingTest, AKeyThatCameUpInAnotherWindowCanBePressedAgain) {
  engine->Set(2, plugin, Saved(0.5f));
  ASSERT_TRUE(Playing(2));
  screen.Hold("a", true);
  EXPECT_TRUE(Hears("a"));
  engine->Show(2);  // Which has the focus then.
  EXPECT_TRUE(Hears(""));
  screen.Hold("a", false);
  EXPECT_TRUE(Until([&] {
    Type("s");
    return std::ranges::count(heard, juce::String("s")) > 0;
  }));
  ASSERT_TRUE(Hears(""));
  engine->Show(1);
  Settle();
  screen.Hold("a", true);
  EXPECT_TRUE(Hears("a"));
  screen.Hold("a", false);
  EXPECT_TRUE(Hears(""));
}

TEST_F(TypingTest, NothingIsHeldOnceTheWindowHasGone) {
  screen.Hold("a", true);
  EXPECT_TRUE(Hears("a"));
  screen.Close("Faulty");
  EXPECT_TRUE(Hears(""));
}

TEST_F(TypingTest, NothingIsHeldOnceThePluginHasCrashed) {
  screen.Hold("a", true);
  EXPECT_TRUE(Hears("a"));
  Press(1, testing::kAbortsInItsWindow);
  EXPECT_TRUE(Hears(""));
}

// Both have the same code.
TEST_F(WindowTest, OneThatFailsInItsWindowIsToBlame) {
  for (const auto& [fault, state] : {std::pair{testing::kAbortsInItsWindow, State::kCrashed},
                                     std::pair{testing::kHangsInItsWindow, State::kHung}}) {
    engine = Make(juce::RelativeTime::seconds(2));
    engine->Set(1, plugin, Saved(0.5f));
    engine->Set(2, plugin, Saved(1.0f));
    ASSERT_TRUE(Playing(1) && Playing(2));
    asking = false;
    engine->Show(2);
    ASSERT_TRUE(Seen(2));
    Press(2, fault);
    ASSERT_TRUE(Until([&] { return StateOf(2) != State::kPlaying; }));
    EXPECT_EQ(StateOf(2), state);
    ASSERT_TRUE(Playing(1));
    EXPECT_TRUE(Sounds(1, 0.5f));
  }
}

TEST_F(EngineTest, OneThatFailsAsItIsReplacedIsNotTheNewOnesFault) {
  for (const auto fault : {testing::kAbortsAsItGoes, testing::kHangsAsItGoes}) {
    engine = Make(juce::RelativeTime::seconds(2));
    engine->Set(1, plugin, Saved(0.5f));
    ASSERT_TRUE(Playing(1));
    Press(1, fault);
    std::this_thread::sleep_for(std::chrono::milliseconds(500));  // It means it by now.
    engine->Set(1, plugin, Saved(1.0f));
    ASSERT_TRUE(Until([&] { return StateOf(1) != State::kLoading; }));
    EXPECT_EQ(StateOf(1), State::kPlaying);
    EXPECT_TRUE(Sounds(1, 1.0f));
  }
}

// A new song's plug-in, so that the song can be saved whole.
TEST_F(EngineTest, FetchesTheSettingsOfOneThatCameWithNone) {
  engine->Set(1, plugin, {});
  EXPECT_TRUE(Until([&] { return !engine->tracks().at(1).settings.isEmpty(); }));
}

TEST_F(EngineTest, OneThatCrashesAsItLoadsIsTurnedOffAndTheRestLoad) {
  engine->Set(1, plugin, Saved(0.5f));
  engine->Set(2, plugin, Saved(testing::kDeadlyLevel));
  engine->Set(3, plugin, Saved(1.0f));
  ASSERT_TRUE(Until([&] { return StateOf(2) != State::kLoading; }));
  EXPECT_EQ(StateOf(2), State::kCrashed);
  ASSERT_TRUE(Playing(1) && Playing(3));
}

TEST_F(EngineTest, SaysWhyOneCouldNotBeLoaded) {
  plugin.fileOrIdentifier = "/nonexistent/Gone.vst3";
  engine->Set(1, plugin, At(0.5f));
  ASSERT_TRUE(Until([&] { return StateOf(1) != State::kLoading; }));
  EXPECT_EQ(StateOf(1), State::kFailed);
  EXPECT_TRUE(engine->tracks().at(1).error.isNotEmpty());
  EXPECT_EQ(engine->tracks().at(1).settings, At(0.5f));
}

TEST_F(EngineTest, PlaysASongFromAnywhereAndSaysWhereItIs) {
  // Before there is anything to play them.
  engine->SetNotes(1, {{4 * kTicksPerBeat, 1000 * kTicksPerBeat, kNote}});
  engine->SetTimeline({.tempo = {{0, 240}}});
  engine->Set(1, plugin, {});
  ASSERT_TRUE(Playing(1));
  EXPECT_FALSE(engine->playing());
  EXPECT_TRUE(Silent());

  engine->PlaySong(3 * kTicksPerBeat);
  EXPECT_TRUE(engine->playing());
  EXPECT_EQ(engine->position(), 3 * kTicksPerBeat);
  EXPECT_TRUE(Hears(0.25f));
  EXPECT_TRUE(Until([&] { return engine->position() > 4 * kTicksPerBeat; }, 1));
  EXPECT_LT(engine->position(), 100 * kTicksPerBeat);

  engine->StopSong();
  EXPECT_FALSE(engine->playing());
  std::this_thread::sleep_for(std::chrono::milliseconds(200));
  EXPECT_TRUE(Silent());
  const double stopped = engine->position();
  EXPECT_GE(stopped, 4 * kTicksPerBeat);
  EXPECT_FALSE(Until([&] { return engine->position() != stopped; }, 1));
}

// Notes all the way, so that it is heard wherever it plays.
std::vector<Note> Quarters() {
  std::vector<Note> notes;
  for (int i = 0; i < 1000; ++i)
    notes.push_back({i * kTicksPerBeat / 4, kTicksPerBeat / 4, static_cast<std::uint8_t>(kNote)});
  return notes;
}

TEST_F(EngineTest, SaysWhereInTheSongAKeyWasPlayed) {
  engine->Set(2, plugin, {});
  ASSERT_TRUE(Playing(2));
  engine->Listen(2);
  ASSERT_TRUE(KeyboardIsOpen());
  std::vector<Engine::Heard> heard;
  engine->on_played = [&](const auto& each) { heard.push_back(each); };
  ASSERT_TRUE(KeyboardPlays(0.25f));
  engine->Tick();
  EXPECT_TRUE(heard.empty());  // As the song doesn't play.
  StrikeOff();
  std::this_thread::sleep_for(std::chrono::milliseconds(300));  // Or it is early for the start.

  engine->SetTimeline({.tempo = {}, .loop = Loop{0, kTicksPerBeat}});
  engine->PlaySong(0);
  ASSERT_TRUE(Until([&] { return engine->position() > 0; }));
  ASSERT_TRUE(Until([&] { return engine->pass() == 2; }));
  StrikeOn();
  engine->Play(2, juce::MidiMessage::noteOff(1, kNote));
  ASSERT_TRUE(Until([&] { return heard.size() == 2; }));
  for (const auto& each : heard) {
    EXPECT_EQ(each.track, 2);
    EXPECT_GE(each.tick, 0);
    EXPECT_LT(each.tick, kTicksPerBeat);
    EXPECT_GE(each.pass, 2);
    EXPECT_EQ(each.message.getNoteNumber(), kNote);
  }
}

TEST_F(EngineTest, SaysWhatWasPlayedJustBeforeItStoppedOrStartedAgain) {
  engine->Set(1, plugin, {});
  ASSERT_TRUE(Playing(1));
  std::vector<juce::MidiMessage> heard;
  engine->on_played = [&](const auto& each) { heard.push_back(each.message); };
  engine->PlaySong(0);
  ASSERT_TRUE(Until([&] { return engine->position() > kTicksPerBeat; }));
  const auto wait = [] { std::this_thread::sleep_for(std::chrono::milliseconds(300)); };
  Press(1);
  wait();  // As the app does something else.
  engine->PlaySong(0);
  EXPECT_EQ(heard.size(), 1u);
  ASSERT_TRUE(Until([&] { return engine->position() > kTicksPerBeat; }));
  engine->Play(1, juce::MidiMessage::channelPressureChange(1, 50));
  wait();
  engine->StopSong();
  ASSERT_EQ(heard.size(), 2u);
  EXPECT_EQ(heard[1].getRawDataSize(), 2);
  EXPECT_EQ(heard[1].getChannelPressureValue(), 50);
}

TEST_F(EngineTest, SaysNothingOfAKeyFromBeforeItWentElsewhere) {
  engine->Set(1, plugin, {});
  ASSERT_TRUE(Playing(1));
  int heard = 0;
  engine->on_played = [&](const auto&) { ++heard; };
  engine->PlaySong(0);
  ASSERT_TRUE(Until([&] { return engine->position() > kTicksPerBeat; }));
  Press(1);
  engine->PlaySong(100 * kTicksPerBeat);  // Before the engine has played on.
  EXPECT_FALSE(Until([&] { return heard > 0; }, 1));
}

TEST_F(EngineTest, SaysWhatWasPlayedOnAPluginJustBeforeItWent) {
  engine->Set(1, plugin, {});
  ASSERT_TRUE(Playing(1));
  std::vector<bool> heard;  // Whether each is a key that goes down.
  engine->on_played = [&](const auto& each) { heard.push_back(each.message.isNoteOn()); };
  size_t before = 0;
  engine->on_cut = [&](int) { before = heard.size(); };
  engine->PlaySong(0);
  ASSERT_TRUE(Until([&] { return engine->position() > 0; }));
  Press(1);
  engine->Play(1, juce::MidiMessage::noteOff(1, kNote));
  std::this_thread::sleep_for(std::chrono::milliseconds(300));  // As the app does something else.
  engine->Set(1, plugin, {});
  EXPECT_EQ(heard, (std::vector<bool>{true, false}));
  EXPECT_EQ(before, 2u);
}

// Nothing says that those are let go of.
TEST_F(EngineTest, SaysWhenTheKeysThatATrackHoldsAreCutOff) {
  std::vector<int> cut;
  engine->on_cut = [&](int track) { cut.push_back(track); };
  for (const int track : {1, 2}) engine->Set(track, plugin, {});
  ASSERT_TRUE(Playing(1) && Playing(2));
  EXPECT_TRUE(cut.empty());
  engine->Set(1, plugin, {});
  EXPECT_EQ(std::exchange(cut, {}), (std::vector<int>{1}));
  ASSERT_TRUE(Playing(1));
  Press(2, testing::kAborts);
  ASSERT_TRUE(Until([&] { return StateOf(2) == State::kCrashed; }));
  EXPECT_EQ(std::exchange(cut, {}), (std::vector<int>{1, 2}));
  ASSERT_TRUE(Playing(1));
  engine->Remove(1);
  EXPECT_EQ(cut, (std::vector<int>{1}));
}

TEST_F(EngineTest, TheLoopIsCountedOnThroughACrash) {
  for (const int track : {1, 2}) engine->Set(track, plugin, {});
  ASSERT_TRUE(Playing(1) && Playing(2));
  engine->SetTimeline({.tempo = {{0, 240}}, .loop = Loop{0, kTicksPerBeat}});
  std::vector<int> passes;
  engine->on_played = [&](const auto& each) { passes.push_back(each.pass); };
  engine->PlaySong(0);
  ASSERT_TRUE(Until([&] { return engine->pass() == 2; }));
  Press(2, testing::kAborts);
  ASSERT_TRUE(Until([&] { return StateOf(2) == State::kCrashed; }));
  const int crashed = engine->pass();
  EXPECT_GE(crashed, 2);
  ASSERT_TRUE(Playing(1));
  ASSERT_TRUE(Until([&] {
    EXPECT_GE(engine->pass(), crashed);
    return engine->pass() > crashed;
  }));
  passes.clear();  // Of what crashed it.
  Press(1);
  ASSERT_TRUE(Until([&] { return !passes.empty(); }));
  EXPECT_GT(passes.back(), crashed);
  engine->PlaySong(0);
  EXPECT_EQ(engine->pass(), 0);
}

TEST_F(EngineTest, CountsInAgainIfACrashCutTheCountShort) {
  for (const int track : {1, 2}) engine->Set(track, plugin, {});
  ASSERT_TRUE(Playing(1) && Playing(2));
  engine->PlaySong(0, true);
  ASSERT_TRUE(Until([&] { return engine->count() == 3; }));
  Press(2, testing::kAborts);
  ASSERT_TRUE(Until([&] { return StateOf(2) == State::kCrashed; }));
  EXPECT_TRUE(Until([&] { return engine->count() == 4; }));
  EXPECT_EQ(engine->position(), 0);
  engine->StopSong();
  EXPECT_EQ(engine->count(), 0);
}

TEST_F(EngineTest, CountsInButNotAgainAfterACrash) {
  for (const int track : {1, 2}) engine->Set(track, plugin, {});
  engine->SetNotes(1, Quarters());
  engine->SetTimeline({.tempo = {{0, 240}}});
  ASSERT_TRUE(Playing(1) && Playing(2));
  engine->PlaySong(0, true);  // For a second.
  EXPECT_TRUE(Until([&] { return engine->count() == 2; }));
  EXPECT_EQ(engine->position(), 0);
  EXPECT_TRUE(engine->playing());
  ASSERT_TRUE(Until([&] { return engine->position() > kTicksPerBeat; }));
  Press(2, testing::kAborts);
  ASSERT_TRUE(Until([&] { return StateOf(2) == State::kCrashed; }));
  const double crashed = engine->position();
  ASSERT_TRUE(Playing(1));
  EXPECT_TRUE(Until([&] { return engine->position() > crashed + kTicksPerBeat / 4; }, 1));
}

TEST_F(EngineTest, AnotherInstrumentPlaysTheSameNotesAndARemovedTrackNone) {
  engine->Set(1, plugin, {});
  engine->SetNotes(1, {{0, kTicksPerBeat / 4, kNote}});
  engine->SetTimeline({.tempo = {}, .loop = Loop{0, 100 * kTicksPerBeat}});
  engine->Set(1, plugin, Saved(0.5f));
  ASSERT_TRUE(Playing(1));
  engine->PlaySong(0);
  EXPECT_TRUE(Hears(0.5f));
  engine->Remove(1);
  engine->Set(1, plugin, {});
  ASSERT_TRUE(Playing(1));
  engine->PlaySong(0);
  EXPECT_TRUE(Silent());
}

TEST_F(EngineTest, ATrackKeepsItsMixWhateverItsPluginDoes) {
  constexpr double kHalf = -6.020599913279624;  // Decibels.
  engine->SetMix(1, {.volume = kHalf});         // Before there is one.
  engine->Set(1, plugin, Saved(0.5f));
  engine->Set(2, plugin, {});
  ASSERT_TRUE(Playing(1) && Playing(2));
  EXPECT_TRUE(Sounds(1, 0.25f));
  engine->SetMix(1, {.volume = 2 * kHalf});
  EXPECT_TRUE(Sounds(1, 0.125f));
  Press(2, testing::kAborts);
  ASSERT_TRUE(Until([&] { return StateOf(2) == State::kCrashed; }));
  ASSERT_TRUE(Playing(1));
  EXPECT_TRUE(Sounds(1, 0.125f));
  engine->Set(1, plugin, Saved(0.2f));
  ASSERT_TRUE(Playing(1));
  EXPECT_TRUE(Sounds(1, 0.05f));
  engine->Remove(1);
  engine->Set(1, plugin, Saved(0.2f));
  ASSERT_TRUE(Playing(1));
  EXPECT_TRUE(Sounds(1, 0.2f));
}

TEST_F(EngineTest, TheMixIsAsLoudAfterACrash) {
  engine->SetMix(kMix, {.volume = -20.0});
  engine->SetCurves(kMix, {.volume = {{0, 0.0f}}});
  engine->Set(1, plugin, Saved(0.5f));
  engine->Set(2, plugin, {});
  ASSERT_TRUE(Playing(1) && Playing(2));
  EXPECT_TRUE(Sounds(1, 0.5f));
  Press(2, testing::kAborts);
  ASSERT_TRUE(Until([&] { return StateOf(2) == State::kCrashed; }));
  ASSERT_TRUE(Playing(1));
  EXPECT_TRUE(Sounds(1, 0.5f));
  engine->SetCurves(kMix, {});
  EXPECT_TRUE(Sounds(1, 0.05f));
}

TEST_F(EngineTest, EachTrackHasAMeter) {
  engine->Set(1, plugin, {});
  engine->Set(1, plugin, Saved(0.5f));  // So the second track isn't the engine's second plug-in.
  engine->Set(2, plugin, Saved(0.5f));
  EXPECT_EQ(engine->TakePeak(1), 0.0f);
  ASSERT_TRUE(Playing(1) && Playing(2));
  Press(2);
  EXPECT_TRUE(Until([&] { return std::abs(engine->TakePeak(2) - 0.5f) < 1e-4f; }));
  EXPECT_EQ(engine->TakePeak(1), 0.0f);
  EXPECT_EQ(engine->TakePeak(3), 0.0f);  // Which isn't there.
  LetGo(2);
  EXPECT_TRUE(Until([&] { return engine->TakePeak(2) == 0.0f; }));
}

TEST_F(EngineTest, ATrackAndTheMixGoThroughTheirEffects) {
  SetChain(1, {{{10}, {11}}});
  SetChain(kMix, {{{12}}});
  engine->Set(1, plugin, Saved(0.5f));
  engine->Set(2, plugin, Saved(0.5f));
  engine->Set(10, effect, Half());
  engine->Set(11, effect, Half());
  ASSERT_TRUE(Playing(1) && Playing(2) && Playing(10) && Playing(11));
  EXPECT_TRUE(Sounds(1, 0.125f));
  engine->Set(12, effect, Half());
  ASSERT_TRUE(Playing(12));
  EXPECT_TRUE(Sounds(1, 0.0625f));
  EXPECT_TRUE(Sounds(2, 0.25f));
  SetChain(1, {{{11}, {10, false}}});
  EXPECT_TRUE(Sounds(1, 0.125f));
  engine->Remove(11);
  SetChain(1, {{{10, false}}});
  EXPECT_TRUE(Sounds(1, 0.25f));
  SetChain(1, {{{10}}});
  engine->Set(1, plugin, Saved(0.2f));  // Which goes through the same.
  ASSERT_TRUE(Playing(1));
  EXPECT_TRUE(Sounds(1, 0.05f));
  engine->Remove(1);
  SetChain(1, {});
  engine->Set(1, plugin, Saved(0.2f));
  ASSERT_TRUE(Playing(1));
  EXPECT_TRUE(Sounds(1, 0.1f));
}

TEST_F(EngineTest, ATrackIsSilentWhileAnEffectOnItHasCrashed) {
  SetChain(1, {{{10}}});
  engine->Set(1, plugin, Saved(0.95f));
  engine->Set(2, plugin, Saved(0.5f));
  engine->Set(10, effect, Half());
  ASSERT_TRUE(Playing(1) && Playing(2) && Playing(10));
  Press(1);
  ASSERT_TRUE(Until([&] { return StateOf(10) == State::kCrashed; }));
  ASSERT_TRUE(Playing(1) && Playing(2));
  EXPECT_TRUE(Sounds(2, 0.5f));
  EXPECT_TRUE(Until([&] { return Silent(); }));  // So that what is heard next is the other's.
  Press(1);
  EXPECT_TRUE(Silent());
  SetChain(1, {{{10, false}}});
  EXPECT_TRUE(Sounds(1, 0.95f));
  SetChain(1, {{{10}}});
  EXPECT_TRUE(Until([&] { return Silent(); }));  // What it is told is on its way.
  Press(1);
  EXPECT_TRUE(Silent());
  engine->Set(1, plugin, Saved(0.5f));
  engine->TurnOn(10);
  ASSERT_TRUE(Playing(1) && Playing(10));
  EXPECT_TRUE(Sounds(1, 0.25f));
}

TEST_F(EngineTest, NothingIsHeardWhileAnEffectOnTheMixHasCrashed) {
  SetChain(kMix, {{{10}}});
  engine->Set(1, plugin, Saved(0.95f));
  engine->Set(2, plugin, Saved(0.5f));
  engine->Set(10, effect, Half());
  ASSERT_TRUE(Playing(1) && Playing(2) && Playing(10));
  Press(1);
  ASSERT_TRUE(Until([&] { return StateOf(10) == State::kCrashed; }));
  ASSERT_TRUE(Playing(1) && Playing(2));
  Press(2);
  EXPECT_TRUE(Silent());
  engine->Remove(10);
  SetChain(kMix, {});
  EXPECT_TRUE(Hears(0.5f));
}

TEST_F(EngineTest, AnEffectThatCannotBeLoadedIsPassedBy) {
  auto missing = effect;
  missing.fileOrIdentifier = "/nowhere.vst3";
  SetChain(1, {{{10}}});
  engine->Set(1, plugin, Saved(0.5f));
  engine->Set(10, missing, {});
  ASSERT_TRUE(Playing(1));
  ASSERT_TRUE(Until([&] { return StateOf(10) == State::kFailed; }));
  EXPECT_TRUE(Sounds(1, 0.5f));
}

// It could be what keeps the sound from being too loud.
TEST_F(EngineTest, NothingIsHeardWithoutAnEffectThatIsOnItsWayBack) {
  SetChain(kMix, {{{10}}});
  engine->Set(1, plugin, Saved(0.95f));
  engine->Set(2, plugin, Saved(0.5f));
  engine->Set(3, plugin, Saved(0.5f));
  engine->Set(10, effect, Saved(effect, testing::kSlowLevel));
  ASSERT_TRUE(Playing(1) && Playing(2) && Playing(3) && Playing(10));
  const auto loudest_until_back = [&] {
    float loudest = 0.0f;
    EXPECT_TRUE(Until([&] {
      Press(2);
      loudest = std::max(loudest, engine->TakePeak());
      return StateOf(10) == State::kPlaying;
    }));
    return loudest;
  };
  Press(3, testing::kAborts);  // Not its fault.
  ASSERT_TRUE(Until([&] { return StateOf(3) == State::kCrashed; }));
  EXPECT_LT(loudest_until_back(), 0.41f);
  ASSERT_TRUE(Playing(1));  // It may be back later than the effect.
  Press(1);
  ASSERT_TRUE(Until([&] { return StateOf(10) == State::kCrashed; }));
  ASSERT_TRUE(Playing(1) && Playing(2));
  engine->TurnOn(10);
  EXPECT_LT(loudest_until_back(), 0.41f);
  EXPECT_TRUE(Hears(0.4f));
}

TEST_F(EngineTest, NothingIsHeardWithoutAnEffectThatDoesNotComeBack) {
  const auto bundle = juce::File(::testing::TempDir())
                          .getChildFile("going")
                          .getChildFile(Runfile("FAULTY_EFFECT").getFileName());
  ASSERT_TRUE(Runfile("FAULTY_EFFECT").copyDirectoryTo(bundle));
  auto going = effect;
  going.fileOrIdentifier = bundle.getFullPathName();
  SetChain(kMix, {{{10}}});
  engine->Set(1, plugin, Saved(0.95f));
  engine->Set(10, going, Half());
  ASSERT_TRUE(Playing(1) && Playing(10));
  Press(1);
  ASSERT_TRUE(Until([&] { return StateOf(10) == State::kCrashed; }));
  ASSERT_TRUE(Playing(1));
  ASSERT_TRUE(bundle.deleteRecursively());
  engine->TurnOn(10);
  ASSERT_TRUE(Until([&] { return StateOf(10) == State::kFailed; }));
  Press(1);
  EXPECT_TRUE(Silent());
  SetChain(kMix, {{{10, false}}});
  EXPECT_TRUE(Sounds(1, 0.95f));
}

TEST_F(EngineTest, BusesAreMixedAndHaveEffectsAndMetersAsTracksDo) {
  SetChain(5, {.links = {{10}}, .bus = true});
  engine->SetMix(5, {.pan = -1.0});
  SetChain(1, {.out = {5}});
  SetChain(2, {.out = {kMix, 0.0f}, .sends = {{5, 0.5f}}});
  engine->Set(1, plugin, Saved(0.4f));
  engine->Set(2, plugin, Saved(0.4f));
  engine->Set(10, effect, Half());
  ASSERT_TRUE(Playing(1) && Playing(2) && Playing(10));
  EXPECT_TRUE(Sounds(1, 0.2f));
  Press(1);
  Press(2);
  EXPECT_TRUE(Hears(0.3f));
  EXPECT_TRUE(Until([&] { return std::abs(engine->TakePeak(5) - 0.3f) < 1e-4f; }, 5));
  engine->SetMix(5, {.mute = true});
  EXPECT_TRUE(Until([&] { return Silent(); }));
  engine->SetMix(5, {});
  EXPECT_TRUE(Hears(0.3f));
  // Another with the same number is mixed as if there had been none.
  engine->SetMix(5, {.mute = true});
  engine->Remove(5);
  engine->SetMix(5, {});
  EXPECT_TRUE(Hears(0.3f));
  chains.erase(5);
  engine->SetChains(chains);  // So it goes straight to the mix.
  EXPECT_TRUE(Hears(0.4f));
}

// All of it is told again to the next process.
TEST_F(EngineTest, BusesComeBackAfterACrash) {
  SetChain(5, {.links = {{10}}, .bus = true});
  engine->SetMix(5, {.volume = Mix::kQuietest});
  SetChain(1, {.out = {5}});
  SetChain(2, {.out = {5}});
  engine->Set(1, plugin, Saved(0.4f));
  engine->Set(2, plugin, Saved(0.4f));
  engine->Set(10, effect, Half());
  ASSERT_TRUE(Playing(1) && Playing(2) && Playing(10));
  Press(2, testing::kAborts);
  ASSERT_TRUE(Until([&] { return StateOf(2) == State::kCrashed; }));
  ASSERT_TRUE(Playing(1) && Playing(10));
  Press(1);
  EXPECT_TRUE(Silent());
  engine->SetMix(5, {});
  EXPECT_TRUE(Hears(0.2f));
}

TEST_F(EngineTest, ABusIsSilentWhileAnEffectOnItHasCrashed) {
  SetChain(5, {.links = {{10}}, .bus = true});
  SetChain(1, {.out = {5}});
  engine->Set(1, plugin, Saved(0.95f));
  engine->Set(2, plugin, Saved(0.5f));
  engine->Set(10, effect, Half());
  ASSERT_TRUE(Playing(1) && Playing(2) && Playing(10));
  Press(1);
  ASSERT_TRUE(Until([&] { return StateOf(10) == State::kCrashed; }));
  ASSERT_TRUE(Playing(1) && Playing(2));
  Press(1);
  EXPECT_TRUE(Silent());
  EXPECT_TRUE(Sounds(2, 0.5f));
}

TEST_F(EngineTest, ASidechainIsThereOnlyWhileItHearsSomething) {
  engine->SetMix(1, {.mute = true});
  SetChain(2, {{{10}}});
  engine->Set(1, plugin, Saved(0.1f));
  engine->Set(2, plugin, Saved(0.6f));
  engine->Set(10, effect, Half());
  ASSERT_TRUE(Playing(1) && Playing(2) && Playing(10));
  EXPECT_TRUE(engine->tracks().at(10).sidechain);
  EXPECT_FALSE(engine->tracks().at(1).sidechain);
  // Its own and the one that JUCE adds, but none for a MIDI controller.
  std::vector<std::string> names;
  for (const auto& each : engine->tracks().at(1).parameters) names.push_back(each.name);
  EXPECT_EQ(names, (std::vector<std::string>{"Level", "Bypass", "Program"}));
  Press(1);
  EXPECT_TRUE(Sounds(2, 0.3f));
  Press(2);
  SetChain(2, {{{10, true, 1}}});
  EXPECT_TRUE(Hears(0.25f));
  engine->Set(1, plugin, Saved(0.2f));  // Another number.
  ASSERT_TRUE(Playing(1));
  Press(1);
  EXPECT_TRUE(Hears(0.2f));
  engine->Set(10, effect, Half());  // And it has one from the first.
  ASSERT_TRUE(Playing(10));
  EXPECT_TRUE(Hears(0.2f));
  SetChain(2, {{{10}}});
  EXPECT_TRUE(Hears(0.3f));
}

// It would be passed by meanwhile, and lose its tail.
TEST_F(EngineTest, AnEffectThatRefusesItsSidechainStaysAsOtherChainsChange) {
  engine->SetMix(1, {.mute = true});
  SetChain(2, {{{10, true, 1}}});
  engine->Set(1, plugin, Saved(0.1f));
  engine->Set(2, plugin, Saved(0.6f));
  engine->Set(10, effect, Saved(effect, testing::kNoSidechainLevel));
  ASSERT_TRUE(Playing(1) && Playing(2) && Playing(10));
  Press(2);
  ASSERT_TRUE(Hears(0.6f * testing::kNoSidechainLevel));
  engine->TakePeak();
  SetChain(1, {.out = {kMix, 0.5f}});
  EXPECT_FALSE(Until([&] { return engine->TakePeak() > 0.2f; }, 1));
}

// What it holds down could be loud.
TEST_F(EngineTest, NothingGoesPastAnEffectAsItsSidechainIsChosen) {
  engine->SetMix(1, {.mute = true});
  engine->Set(1, plugin, Saved(0.1f));
  engine->Set(2, plugin, Saved(0.6f));
  engine->Set(10, effect, Half());
  ASSERT_TRUE(Playing(1) && Playing(2) && Playing(10));
  for (const int owner : {2, kMix}) {
    SetChain(owner == 2 ? kMix : 2, {});
    SetChain(owner, {{{10}}});
    Press(2);
    ASSERT_TRUE(Hears(0.3f));
    engine->TakePeak();
    for (const int hears : {1, 0}) {
      SetChain(owner, {{{10, true, hears}}});
      EXPECT_FALSE(Until([&] { return engine->TakePeak() > 0.31f; }, 1)) << owner;
      EXPECT_TRUE(Hears(0.3f)) << owner;
    }
  }
}

TEST_F(EngineTest, ASidechainIsOffUnlessItHearsSomething) {
  SetChain(1, {});
  SetChain(2, {{{10}}});
  engine->Set(1, plugin, Saved(0.1f));
  engine->Set(2, plugin, Saved(0.4f));
  engine->Set(10, effect, Saved(effect, testing::kShowsSidechainLevel));
  ASSERT_TRUE(Playing(1) && Playing(2) && Playing(10));
  const float off = 0.4f * testing::kShowsSidechainLevel;
  EXPECT_TRUE(Sounds(2, off));
  Press(2);
  SetChain(2, {{{10, true, 1}}});
  EXPECT_TRUE(Hears(off + testing::kSidechainShows));
  SetChain(2, {{{10}}});
  EXPECT_TRUE(Hears(off));
}

TEST_F(EngineTest, ABusHasNoCurvesOfOneThatHadItsNumber) {
  SetChain(1, {.out = {5}});
  engine->SetCurves(5, {.volume = {{0, Mix::kQuietest}}});
  SetChain(5, {.bus = true});  // After those.
  engine->Set(1, plugin, Saved(0.4f));
  ASSERT_TRUE(Playing(1));
  Press(1);
  EXPECT_TRUE(Silent());
  LetGo(1);
  engine->Remove(5);
  chains.erase(5);
  SetChain(1, {});
  EXPECT_TRUE(Sounds(1, 0.4f));
  chains[1] = {.out = {5}};
  SetChain(5, {.bus = true});
  engine->SetCurves(5, {});
  Press(1);
  EXPECT_TRUE(Until([&] { return engine->TakePeak(5) > 0.39f; }));
}

TEST_F(EngineTest, ATrackHasNoCurvesOfOneThatHadItsNumber) {
  SetChain(1, {});
  engine->SetCurves(1, {.volume = {{0, Mix::kQuietest}}});
  engine->Remove(1);
  engine->Set(1, plugin, Saved(0.4f));
  ASSERT_TRUE(Playing(1));
  EXPECT_TRUE(Sounds(1, 0.4f));
}

TEST_F(EngineTest, CurvesMoveTheMixAndThePluginsAndOutliveACrash) {
  juce::VST3PluginFormatHeadless format;
  juce::String error;
  const auto id_of = [&](const auto& of) {
    const auto made = format.createInstanceFromDescription(of, 48000, 480, error);
    return made->getHostedParameter(0)->getParameterID().toStdString();
  };
  const auto stays = [](float value) { return Curve{{0, value}}; };
  constexpr Tick kLater = 100'000;
  SetChain(1, {.links = {{10}}, .out = {3}});
  SetChain(3, {.bus = true});
  engine->SetCurves(3, {.volume = stays(-6.0205999f)});
  engine->SetCurves(1, {.parameters = {{id_of(plugin), stays(0.8f)}}});
  engine->SetCurves(
      10, {.parameters = {{id_of(effect), {{0, 0.25f}, {kLater, 0.25f}, {kLater, 0.5f}}}}});
  engine->Set(1, plugin, Saved(0.1f));
  engine->Set(2, plugin, Saved(0.1f));
  engine->Set(10, effect, Half());
  ASSERT_TRUE(Playing(1) && Playing(2) && Playing(10));
  EXPECT_TRUE(Sounds(1, 0.025f));  // Only the bus follows before the song plays.
  engine->PlaySong(0);
  EXPECT_TRUE(Sounds(1, 0.1f));
  Press(2, testing::kAborts);
  ASSERT_TRUE(Until([&] { return StateOf(2) == State::kCrashed; }));
  ASSERT_TRUE(Playing(1) && Playing(10));
  EXPECT_TRUE(Sounds(1, 0.1f));
  // Which loads it again for another engine number, and takes the effect out for a moment. Its
  // curve goes on.
  SetChain(1, {.links = {{10, true, 3}}, .out = {}});
  engine->SetCurves(1, {});
  engine->Set(1, plugin, Saved(0.4f));
  ASSERT_TRUE(Playing(1));
  engine->PlaySong(kLater);
  EXPECT_TRUE(Sounds(1, 0.2f));
}

TEST_F(EngineTest, ATrackWithoutAPluginPlaysItsSoundsThroughACrashUntilItHasOne) {
  const auto file = juce::File(::testing::TempDir()).getChildFile("Sound.wav");
  testing::WriteSound(file, testing::Ramp(44100 * 60, 0.25f, 0.0f), 44100);
  constexpr Tick kLong = 120 * kTicksPerBeat;
  engine->SetSounds(3, {{file, 0, kLong}});
  SetChain(3, {.bus = true});
  engine->Set(2, plugin, Saved(0.1f));
  ASSERT_TRUE(Playing(2));
  engine->PlaySong(0);
  EXPECT_TRUE(Hears(0.25f));
  Press(2, testing::kAborts);
  ASSERT_TRUE(Until([&] { return StateOf(2) == State::kCrashed; }));
  EXPECT_TRUE(Hears(0.25f));
  engine->SetSounds(3, {});
  EXPECT_TRUE(Until([&] { return Silent(); }));
  engine->SetSounds(3, {{file, 0, kLong}});
  EXPECT_TRUE(Hears(0.25f));
  // What was in the file isn't kept while nothing plays it.
  SetChain(3, {});
  EXPECT_TRUE(Until([&] { return Silent(); }));
  testing::WriteSound(file, testing::Ramp(44100 * 60, 0.125f, 0.0f), 44100);
  SetChain(3, {.bus = true});
  EXPECT_TRUE(Hears(0.125f));
  SetChain(3, {});
  engine->Set(3, plugin, Saved(0.4f));
  ASSERT_TRUE(Playing(3));
  EXPECT_TRUE(Until([&] { return Silent(); }));
}

TEST_F(EngineTest, SoundsDoNotWaitForASlowPlugin) {
  const auto file = juce::File(::testing::TempDir()).getChildFile("Early.wav");
  testing::WriteSound(file, testing::Ramp(48000 * 30, 0.25f, 0.0f));
  engine = Make();
  SetChain(3, {.bus = true});
  engine->SetSounds(3, {{file, 0, 60 * kTicksPerBeat}});
  engine->Set(1, plugin, Saved(testing::kSlowLevel));
  engine->PlaySong(0);
  EXPECT_TRUE(Hears(0.25f));
  EXPECT_EQ(StateOf(1), State::kLoading);
}

// As another song may have a bus by the same number.
TEST_F(EngineTest, ABusThatIsRemovedKeepsNoSounds) {
  const auto file = juce::File(::testing::TempDir()).getChildFile("Removed.wav");
  testing::WriteSound(file, testing::Ramp(48000 * 30, 0.25f, 0.0f));
  SetChain(3, {.bus = true});
  engine->SetSounds(3, {{file, 0, 60 * kTicksPerBeat}});
  engine->PlaySong(0);
  ASSERT_TRUE(Hears(0.25f));
  engine->Remove(3);
  engine->SetChains(chains);
  engine->SetSounds(3, {});
  EXPECT_TRUE(Until([&] { return Silent(); }, 5));
}

TEST_F(EngineTest, APluginMovesAnotherUntilItCrashes) {
  juce::VST3PluginFormatHeadless format;
  juce::String error;
  const auto id = format.createInstanceFromDescription(plugin, 48000, 480, error)
                      ->getHostedParameter(0)
                      ->getParameterID()
                      .toStdString();
  SetChain(1, {});
  SetChain(2, {.signals = true});
  engine->SetCurves(1, {.parameters = {{id, {{0, 0.25f}}}},
                        .signals = {{2, 0, Signal::To::kParameter, id, 0.5f}}});
  engine->Set(1, plugin, Saved(0.1f));
  engine->Set(2, plugin, Saved(0.5f));  // After what it moves.
  ASSERT_TRUE(Playing(1) && Playing(2));
  EXPECT_TRUE(Sounds(1, 0.25f));
  Press(2);
  EXPECT_TRUE(Sounds(1, 0.5f));  // And nothing of the other.
  Press(2, testing::kAborts);
  ASSERT_TRUE(Until([&] { return StateOf(2) == State::kCrashed; }));
  ASSERT_TRUE(Playing(1));
  EXPECT_TRUE(Sounds(1, 0.25f));
  engine->TurnOn(2);  // With another number for the engine.
  ASSERT_TRUE(Playing(2));
  Press(2);
  EXPECT_TRUE(Sounds(1, 0.5f));
}

TEST_F(EngineTest, APluginThatMovesOthersHasTheirKeys) {
  SetChain(2, {});
  SetChain(1, {.signals = true, .follows = {2}});
  engine->SetCurves(2, {.signals = {{1, 0, Signal::To::kVolume, {}, -1.0f}}});
  engine->Set(1, plugin, Saved(0.5f));
  engine->Set(2, plugin, Saved(0.5f));
  ASSERT_TRUE(Playing(1) && Playing(2));
  Press(2);
  // Half of the way down from 0 dB.
  EXPECT_TRUE(Hears(0.5f * juce::Decibels::decibelsToGain(-33.0f)));
}

TEST_F(EngineTest, SaysWhatAPluginPlaysAndWhereItsKnobsAre) {
  engine->Set(1, plugin, Saved(0.4f));
  ASSERT_TRUE(Playing(1));
  const auto& track = engine->tracks().at(1);
  EXPECT_EQ(track.outputs, (std::vector<std::string>{"Left", "Right"}));
  ASSERT_FALSE(track.parameters.empty());
  EXPECT_NEAR(track.parameters[0].value, 0.4f, 0.01f);
  const auto last = track.settings;
  Press(1, testing::kTurnsUp);
  // Once asked, even if the settings have come already.
  ASSERT_TRUE(Until([&] { return track.settings != last; }));
  bool fetched = false;
  engine->Fetch([&] { fetched = true; });
  ASSERT_TRUE(Until([&] { return fetched; }));
  EXPECT_NEAR(track.parameters[0].value, 0.75f, 0.01f);
}

// It is made for any host, so it is an effect and its outputs are off until they are wanted.
TEST_F(EngineTest, AnyModulatorMovesOthers) {
  ASSERT_FALSE(modulator.isInstrument);
  const std::vector<std::string> all{"Out Left", "Out Right", "Envelope", "Wave"};
  engine->Set(1, modulator, {});
  engine->Set(2, plugin, Saved(0.5f));
  ASSERT_TRUE(Playing(1) && Playing(2));
  const auto& outputs = engine->tracks().at(1).outputs;
  EXPECT_EQ(outputs, (std::vector<std::string>{"Out Left", "Out Right"}));
  // Once it is there, and then from the start.
  SetChain(2, {});
  SetChain(1, {.signals = true});
  engine->SetCurves(2, {.signals = {{1, 3, Signal::To::kVolume, {}, -1.0f}}});
  ASSERT_TRUE(Until([&] { return outputs == all; }));
  EXPECT_EQ(engine->tracks().at(1).main, 2);
  Press(2);
  // A quarter of the way down.
  EXPECT_TRUE(Hears(0.5f * juce::Decibels::decibelsToGain(-16.5f)));
  SetChain(3, {.signals = true});
  engine->Set(3, modulator, {});
  ASSERT_TRUE(Playing(3));
  EXPECT_EQ(engine->tracks().at(3).outputs, all);
  // As others may be where its sound is once it is heard again.
  SetChain(1, {});
  EXPECT_TRUE(Until([&] { return outputs.size() == 2; }));
}

TEST_F(EngineTest, AModulatorIsInterruptedOnlyAsItBeginsToMoveOthers) {
  SetChain(1, {.signals = true});
  SetChain(2, {});
  engine->Set(1, modulator, Saved(1.0f));  // So its outputs stay off, whoever asks.
  engine->Set(2, plugin, Saved(0.5f));
  ASSERT_TRUE(Playing(1) && Playing(2));
  ASSERT_EQ(engine->tracks().at(1).outputs.size(), 2u);
  const auto prepared = [&] {
    bool fetched = false;
    engine->Fetch([&] { fetched = true; });
    EXPECT_TRUE(Until([&] { return fetched; }));
    return engine->tracks().at(1).settings;
  };
  const auto last = prepared();
  SetChain(2, {.out = {kMix, 0.5f}});
  SetChain(1, {.signals = true, .follows = {2}});
  EXPECT_EQ(prepared(), last);
}

// Each song counts its tracks from 1.
TEST_F(EngineTest, ABusHasItsMixFromTheFirstEvenIfATrackHadItsNumber) {
  SetChain(1, {});
  SetChain(5, {});
  engine->Set(1, plugin, Saved(0.4f));
  engine->Set(5, plugin, Saved(0.4f));
  ASSERT_TRUE(Playing(1) && Playing(5));
  engine->Remove(5);
  engine->SetMix(5, {.volume = -20.0});
  chains[5] = {.bus = true};
  chains[1] = {.out = {5}};
  engine->SetChains(chains);
  EXPECT_TRUE(Sounds(1, 0.04f));
}

// Late by a block, it would hear only silence if it also played by itself.
TEST_F(EngineTest, AnEffectCanBeThereBeforeWhatItIsOn) {
  ASSERT_TRUE(Until([&] { return engine->devices().buffer > 0; }));
  const auto late = static_cast<float>(engine->devices().buffer) / 24000.0f;
  SetChain(1, {{{10}}});
  engine->Set(10, effect, Saved(effect, 0.5f, late));
  ASSERT_TRUE(Playing(10));
  engine->Set(1, plugin, Saved(0.5f));
  ASSERT_TRUE(Playing(1));
  EXPECT_TRUE(Sounds(1, 0.25f));
}

TEST_F(EngineTest, TracksStayInTimeWithOneThatBecomesLate) {
  engine->SetTimeline({.tempo = {{0, 120}}, .loop = Loop{0, 4 * kTicksPerBeat}});
  SetChain(2, {{{10}}});
  engine->Set(1, plugin, Saved(0.25f));
  engine->Set(2, plugin, Saved(0.5f));
  engine->Set(10, effect, Saved(effect, testing::kLateLaterLevel, 0.5f));
  ASSERT_TRUE(Playing(1) && Playing(2) && Playing(10));
  for (const int track : {1, 2}) engine->SetNotes(track, {{0, kTicksPerBeat / 4, kNote, 100}});
  engine->PlaySong(0);
  EXPECT_FALSE(Until([] { return false; }, 3));  // The first time round is as it was.
  engine->TakePeak();
  EXPECT_TRUE(Hears(0.45f, 5));  // Both at once.
}

TEST_F(EngineTest, TheSongGoesOnFromWhereAPluginCrashedOnceTheRestAreThere) {
  engine->SetTimeline({.tempo = {{0, 60}}, .loop = Loop{100 * kTicksPerBeat, 101 * kTicksPerBeat}});
  engine->SetNotes(1, Quarters());
  engine->Set(1, plugin, {});
  engine->Set(2, plugin, {});
  engine->Set(3, plugin, Saved(testing::kSlowLevel));
  ASSERT_TRUE(Playing(1) && Playing(2) && Playing(3));
  engine->PlaySong(100 * kTicksPerBeat);
  ASSERT_TRUE(Hears(0.25f));
  Press(2, testing::kAborts);
  ASSERT_TRUE(Until([&] { return StateOf(2) == State::kCrashed; }));
  const double crashed = engine->position();
  EXPECT_GE(crashed, 100 * kTicksPerBeat);
  EXPECT_TRUE(engine->playing());
  ASSERT_TRUE(Playing(1));
  EXPECT_TRUE(Silent());
  EXPECT_EQ(StateOf(3), State::kLoading);
  EXPECT_EQ(engine->position(), crashed);
  ASSERT_TRUE(Playing(3));
  EXPECT_TRUE(Hears(0.25f));
  // Longer than the loop, at the tempo that it had.
  const int before = engine->pass();
  EXPECT_FALSE(Until([&] { return engine->position() >= 101 * kTicksPerBeat; }, 2));
  EXPECT_GE(engine->position(), 100 * kTicksPerBeat);
  EXPECT_GT(engine->pass(), before);
}

TEST_F(EngineTest, ANoteThatIsHeldAsAPluginCrashesSoundsAgain) {
  engine->SetNotes(1, {{0, 1000 * kTicksPerBeat}});
  engine->Set(1, plugin, {});
  engine->Set(2, plugin, {});
  ASSERT_TRUE(Playing(1) && Playing(2));
  engine->PlaySong(0);
  ASSERT_TRUE(Hears(0.25f));
  Press(2, testing::kAborts);
  ASSERT_TRUE(Until([&] { return StateOf(2) == State::kCrashed; }));
  ASSERT_TRUE(Playing(1));
  EXPECT_TRUE(Hears(0.25f));
}

TEST_F(EngineTest, StoppingAfterACrashKeepsThePlace) {
  engine->SetNotes(1, Quarters());
  engine->Set(1, plugin, {});
  engine->Set(2, plugin, {});
  ASSERT_TRUE(Playing(1) && Playing(2));
  engine->PlaySong(100 * kTicksPerBeat);
  ASSERT_TRUE(Hears(0.25f));
  Press(2, testing::kAborts);
  ASSERT_TRUE(Until([&] { return StateOf(2) == State::kCrashed; }));
  const double crashed = engine->position();
  engine->StopSong();
  ASSERT_TRUE(Playing(1));
  engine->StopSong();  // Again, now that it could play.
  EXPECT_TRUE(Silent());
  EXPECT_FALSE(engine->playing());
  EXPECT_EQ(engine->position(), crashed);
}

TEST_F(EngineTest, ARemovedTrackFallsSilentWhileAnotherLoads) {
  engine->SetNotes(1, Quarters());
  engine->Set(1, plugin, {});
  ASSERT_TRUE(Playing(1));
  engine->PlaySong(0);
  ASSERT_TRUE(Hears(0.25f));
  engine->Set(2, plugin, Saved(testing::kSlowLevel));
  engine->Remove(1);
  std::this_thread::sleep_for(std::chrono::milliseconds(200));
  EXPECT_TRUE(Silent());
  EXPECT_EQ(StateOf(2), State::kLoading);
}

TEST_F(EngineTest, TheSongHasStoppedIfItCannotStartAgain) {
  const auto program = juce::File(::testing::TempDir()).getChildFile("engine that goes");
  program.deleteFile();
  ASSERT_EQ(symlink(Runfile("SILENT_ENGINE").getFullPathName().toRawUTF8(),
                    program.getFullPathName().toRawUTF8()),
            0);
  engine = Make(juce::RelativeTime::seconds(30), program);
  engine->Set(1, plugin, {});
  ASSERT_TRUE(Playing(1));
  engine->PlaySong(0);
  ASSERT_TRUE(program.deleteFile());
  Press(1, testing::kAborts);
  ASSERT_TRUE(Until([&] { return StateOf(1) == State::kCrashed; }));
  ASSERT_TRUE(Until([&] { return engine->stopped(); }));
  EXPECT_FALSE(engine->playing());
}

TEST_F(EngineTest, StopsAtOnceWhileAPluginIsSlowToLoad) {
  engine->Set(1, plugin, {});
  engine->SetNotes(1, {{0, 1000 * kTicksPerBeat, kNote}});
  ASSERT_TRUE(Playing(1));
  engine->PlaySong(0);
  ASSERT_TRUE(Hears(0.25f));
  engine->Set(2, plugin, Saved(testing::kSlowLevel));
  engine->StopSong();
  std::this_thread::sleep_for(std::chrono::milliseconds(200));
  EXPECT_TRUE(Silent());
  EXPECT_EQ(StateOf(2), State::kLoading);
}

TEST_F(EngineTest, ASongThatStoppedStaysStoppedAfterACrash) {
  engine->Set(1, plugin, {});
  engine->SetNotes(1, Quarters());
  engine->Set(2, plugin, {});
  ASSERT_TRUE(Playing(1) && Playing(2));
  engine->PlaySong(0);
  ASSERT_TRUE(Hears(0.25f) && Until([&] { return engine->position() > 0; }));
  engine->StopSong();
  Press(2, testing::kAborts);
  ASSERT_TRUE(Until([&] { return StateOf(2) == State::kCrashed; }));
  ASSERT_TRUE(Playing(1));
  const double stopped = engine->position();
  EXPECT_TRUE(Silent());
  EXPECT_FALSE(engine->playing());
  EXPECT_EQ(engine->position(), stopped);
  EXPECT_GT(stopped, 0);
}

TEST_F(EngineTest, BlamesNobodyWhenItCannotKnow) {
  for (const auto fault : {testing::kAbortsOnAThreadOfItsOwn, testing::kIsKilled}) {
    engine = Make();
    engine->Set(1, plugin, Saved(0.5f));
    engine->Set(2, plugin, Saved(1.0f));
    ASSERT_TRUE(Playing(1) && Playing(2));
    Press(1, fault);
    ASSERT_TRUE(Until([&] { return StateOf(1) == State::kLoading; }));
    ASSERT_TRUE(Playing(1) && Playing(2));
    EXPECT_TRUE(Sounds(1, 0.5f));
    EXPECT_FALSE(engine->stopped());
  }
}

TEST_F(EngineTest, StopsWhenItKeepsDyingWithNobodyToBlameUntilItIsStarted) {
  engine->Set(1, plugin, Saved(0.5f));
  for (int death = 1; death <= 3; ++death) {
    ASSERT_TRUE(Playing(1));
    Press(1, testing::kIsKilled);
    ASSERT_TRUE(Until([&] { return StateOf(1) == State::kLoading; }));
    EXPECT_EQ(engine->stopped(), death == 3);
  }
  Press(1);  // And lives.
  EXPECT_EQ(engine->TakePeak(), 0.0f);
  engine->Start();
  EXPECT_FALSE(engine->stopped());
  ASSERT_TRUE(Playing(1));
  EXPECT_TRUE(Sounds(1, 0.5f));
  Press(1, testing::kIsKilled);  // The first in a row again.
  ASSERT_TRUE(Until([&] { return StateOf(1) == State::kLoading; }));
  EXPECT_FALSE(engine->stopped());
}

TEST_F(EngineTest, DoesNotStopForDeathsThatAreFarApartOrExplained) {
  engine->Set(1, plugin, Saved(0.5f));
  engine->Set(2, plugin, Saved(1.0f));
  const auto die = [&](testing::Fault fault) {
    ASSERT_TRUE(Playing(1));
    Press(1, fault);
    ASSERT_TRUE(Until([&] { return StateOf(1) != State::kPlaying; }));
    ASSERT_FALSE(engine->stopped());
    engine->TurnOn(1);
  };
  die(testing::kIsKilled);
  die(testing::kIsKilled);
  ASSERT_TRUE(Playing(1) && Playing(2));
  for (int i = 0; i < 600; ++i) {  // As if for 12 seconds.
    engine->Tick();
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  die(testing::kIsKilled);
  die(testing::kIsKilled);
  die(testing::kAborts);
  die(testing::kIsKilled);
  die(testing::kIsKilled);
}

// Or a song that takes long to load would never count as dying soon.
TEST_F(EngineTest, TimeSpentLoadingIsNotTimeSpentPlaying) {
  engine->Set(1, plugin, Saved(testing::kSlowLevel));
  for (int death = 1; death <= 3; ++death) {
    while (StateOf(1) == State::kLoading) {  // Quickly, for more ticks than it takes to be late.
      engine->Tick();
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    ASSERT_EQ(StateOf(1), State::kPlaying);
    Press(1, testing::kIsKilled);
    ASSERT_TRUE(Until([&] { return StateOf(1) == State::kLoading; }));
  }
  EXPECT_TRUE(engine->stopped());
}

TEST_F(EngineTest, StopsWhenTheProgramCannotRun) {
  engine = Make({}, juce::File("/nonexistent/engine"));
  EXPECT_TRUE(engine->stopped());
  engine->Set(1, plugin, At(0.5f));
  engine->Tick();
  EXPECT_EQ(engine->tracks().size(), 1);
  engine = Make({}, juce::File("/bin/false"));
  EXPECT_TRUE(Until([&] { return engine->stopped(); }));
}

TEST_F(EngineTest, SetTakesTheOldPluginsPlace) {
  engine->Set(1, plugin, Saved(0.5f));
  ASSERT_TRUE(Playing(1));
  engine->Set(1, plugin, Saved(1.0f));
  EXPECT_EQ(StateOf(1), State::kLoading);
  ASSERT_TRUE(Playing(1));
  EXPECT_TRUE(Sounds(1, 1.0f));
}

TEST_F(EngineTest, WhatTheOldPluginStillHadToSayIsNotTheNewOnes) {
  engine->Set(1, plugin, Saved(0.5f));
  ASSERT_TRUE(Playing(1));
  Press(1, testing::kTurnsUp);
  std::this_thread::sleep_for(std::chrono::milliseconds(500));  // It has said it, unheard.
  const auto settings = Saved(1.0f);
  engine->Set(1, plugin, settings);
  engine->Tick();
  EXPECT_EQ(engine->tracks().at(1).settings, settings);
  ASSERT_TRUE(Playing(1));
  EXPECT_EQ(engine->tracks().at(1).settings, settings);
}

TEST_F(EngineTest, RemoveSilencesIt) {
  engine->Set(1, plugin, Saved(0.5f));
  engine->Set(2, plugin, Saved(1.0f));
  ASSERT_TRUE(Playing(1) && Playing(2));
  Press(1);
  ASSERT_TRUE(Until([&] { return engine->TakePeak() == 0.5f; }));
  engine->Remove(1);
  EXPECT_FALSE(engine->tracks().contains(1));
  EXPECT_TRUE(Until([&] { return engine->TakePeak() == 0.0f; }));
  EXPECT_TRUE(Sounds(2, 1.0f));
}

TEST_F(EngineTest, TellsTheAppWhenSomethingChangesAndNotOtherwise) {
  int changes = 0;
  engine->on_change = [&] { ++changes; };
  engine->Set(1, plugin, Saved(0.5f));
  ASSERT_TRUE(Playing(1));
  EXPECT_GT(changes, 0);
  changes = 0;
  EXPECT_FALSE(Until([&] { return changes > 0; }, 1));
  Press(1, testing::kAborts);
  EXPECT_TRUE(Until([&] { return changes > 0; }));
}

TEST_F(EngineTest, LeavesNoProcessBehind) {
  engine->Set(1, plugin, {});
  ASSERT_TRUE(Playing(1));
  EXPECT_EQ(Engines().size(), 1);
  Press(1, testing::kHangs);
  ASSERT_TRUE(Until([&] { return StateOf(1) == State::kHung; }));
  ASSERT_EQ(Engines().size(), 1);
  const pid_t id = Engines()[0];
  kill(id, SIGSTOP);  // Too far gone to notice that the app has.
  waitpid(id, nullptr, WUNTRACED);
  engine.reset();
  EXPECT_TRUE(Engines().empty());
  EXPECT_EQ(kill(id, 0), -1);  // Not even a zombie.
}

TEST_F(EngineTest, EndsWhenTheAppCrashes) {
  GTEST_FLAG_SET(death_test_style, "threadsafe");
  EXPECT_EXIT(raise(SIGKILL), ::testing::KilledBySignal(SIGKILL), "");  // With one of its own.
  EXPECT_TRUE(Until([] { return Engines().size() == 1; }, 10));
}

}  // namespace
}  // namespace engine
