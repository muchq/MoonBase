#include "domains/media/apps/studio/transport.h"

#include <fcntl.h>
#include <gtest/gtest.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <functional>
#include <string>
#include <thread>
#include <vector>

namespace studio {
namespace {

using engine::Loop;
using engine::Note;

constexpr engine::Tick kBeat = engine::kTicksPerBeat, kBar = 4 * kBeat;

juce::File Runfile(const char* variable) {
  return juce::File::getCurrentWorkingDirectory().getChildFile(std::getenv(variable));
}

class TransportTest : public ::testing::Test {
 protected:
  void SetUp() override {
    juce::VST3PluginFormatHeadless format;
    juce::OwnedArray<juce::PluginDescription> found;
    format.findAllTypesForFile(found, Runfile("FAULTY").getFullPathName());
    session.SetInstalled({*found[0]});
    session.Edit("a quick song", [](auto& song) { song.tempo = {{0, 240}}; });
    ASSERT_TRUE(Until([&] { return session.playing(); }));
  }

  [[nodiscard]] bool Until(const std::function<bool()>& so, int seconds = 30) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    while (std::chrono::steady_clock::now() < end) {
      if (so()) return true;
      session.engine().Tick();
      transport.Tick();
      std::this_thread::sleep_for(std::chrono::milliseconds(engine::Engine::kTickMs));
    }
    return false;
  }
  [[nodiscard]] bool Passes(double tick) {
    return Until([&] { return transport.position() > tick; });
  }
  void Wait(int milliseconds) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(milliseconds);
    (void)Until([&] { return std::chrono::steady_clock::now() >= end; });
  }
  void Press(int key = 60) { session.Play(juce::MidiMessage::noteOn(1, key, juce::uint8{90})); }
  void LetGo(int key = 60) { session.Play(juce::MidiMessage::noteOff(1, key)); }
  std::vector<Note> Notes(size_t track = 0) const {
    return project::NotesOf(session.song().tracks.at(track));
  }

  static std::string Pipe() {
    const auto pipe = ::testing::TempDir() + "keyboard" + std::to_string(getpid());
    unlink(pipe.c_str());
    EXPECT_EQ(mkfifo(pipe.c_str(), 0600), 0);
    return pipe;
  }
  // On the keyboard that is plugged in, a key and then its end.
  void Strike(int key) {
    const int keyboard = open(std::getenv("KEYBOARD"), O_RDWR);
    for (const auto& message :
         {juce::MidiMessage::noteOn(1, key, juce::uint8{90}), juce::MidiMessage::noteOff(1, key)})
      EXPECT_EQ(write(keyboard, message.getRawData(), 3), 3);
    close(keyboard);
  }

  const juce::ScopedJuceInitialiser_GUI juce_;
  Session session{[] {
                    setenv("KEYBOARD", Pipe().c_str(), 1);
                    return Runfile("SILENT_ENGINE");
                  }(),
                  juce::File(::testing::TempDir()).getChildFile("Untitled.mqstudio")};
  Transport transport{session};
};

TEST_F(TransportTest, PlaysFromWhereItWasPutAndStaysWhereItStopped) {
  EXPECT_EQ(transport.position(), 0);
  transport.GoTo(2 * kBar);
  EXPECT_EQ(transport.position(), 2 * kBar);
  EXPECT_FALSE(transport.playing());
  int changes = 0;
  transport.on_change = [&] { ++changes; };
  transport.Play();
  EXPECT_TRUE(transport.playing());
  EXPECT_FALSE(transport.recording());
  EXPECT_EQ(changes, 1);
  ASSERT_TRUE(Passes(2 * kBar));
  EXPECT_LT(transport.position(), 3 * kBar);
  transport.Stop();
  EXPECT_FALSE(transport.playing());
  EXPECT_EQ(changes, 2);
  Wait(200);
  const double stopped = transport.position();
  EXPECT_GT(stopped, 2 * kBar);
  Wait(200);
  EXPECT_EQ(transport.position(), stopped);
  transport.Play();  // On from there.
  ASSERT_TRUE(Passes(stopped));
  EXPECT_LT(transport.position(), stopped + kBar);
}

TEST_F(TransportTest, GoesElsewhereAsItPlays) {
  transport.Play();
  ASSERT_TRUE(Passes(0));
  transport.GoTo(100 * kBar);
  EXPECT_TRUE(transport.playing());
  EXPECT_EQ(transport.position(), 100 * kBar);
  ASSERT_TRUE(Passes(100 * kBar));
}

TEST_F(TransportTest, RecordsWhatIsPlayedAfterTheCountAsOneStep) {
  transport.Record();
  EXPECT_TRUE(transport.playing());
  EXPECT_TRUE(transport.recording());
  ASSERT_TRUE(Until([&] { return transport.count() > 0; }));
  EXPECT_EQ(transport.position(), 0);
  ASSERT_TRUE(Passes(kBeat));
  EXPECT_EQ(transport.count(), 0);
  for (const int key : {60, 64}) {
    Press(key);
    Wait(100);
    LetGo(key);
    ASSERT_TRUE(Until([&] { return !Notes().empty() && Notes().back().key == key; }));
  }
  EXPECT_TRUE(transport.recording());
  const auto notes = Notes();
  ASSERT_EQ(notes.size(), 2u);
  EXPECT_GT(notes[0].start, kBeat / 2);
  EXPECT_GT(notes[1].start, notes[0].start);
  EXPECT_NEAR(notes[0].length, kBeat * 0.4, kBeat * 0.2);
  transport.Stop();
  EXPECT_FALSE(transport.recording());
  EXPECT_EQ(session.undoes(), "recording");
  session.Undo();
  EXPECT_TRUE(Notes().empty());
  EXPECT_EQ(session.undoes(), "a quick song");
}

TEST_F(TransportTest, NeedNotCountIn) {
  transport.SetCountsIn(false);
  transport.Record();
  ASSERT_TRUE(Until([&] {
    EXPECT_EQ(transport.count(), 0);
    return transport.position() > 0;
  }));
}

TEST_F(TransportTest, KeepsAKeyThatIsHeldAsItStops) {
  transport.SetCountsIn(false);
  transport.Record();
  ASSERT_TRUE(Passes(kBeat));
  Press();
  Wait(300);
  EXPECT_TRUE(Notes().empty());
  const double at = transport.position();
  transport.Stop();
  ASSERT_EQ(Notes().size(), 1u);
  const auto note = Notes()[0];
  EXPECT_NEAR(static_cast<double>(note.start + note.length), at, kBeat * 0.2);
}

TEST_F(TransportTest, RecordsFromAnywhereAndPlaysOn) {
  transport.Play();
  ASSERT_TRUE(Passes(0));
  Press(50), LetGo(50);
  Wait(200);
  EXPECT_TRUE(Notes().empty());
  transport.Record();
  EXPECT_TRUE(transport.recording());
  EXPECT_EQ(transport.count(), 0);
  Press(60), LetGo(60);
  ASSERT_TRUE(Until([&] { return Notes().size() == 1; }));
  Press(62);
  Wait(200);
  transport.Record();  // Which ends that one.
  EXPECT_FALSE(transport.recording());
  EXPECT_TRUE(transport.playing());
  EXPECT_EQ(Notes().size(), 2u);
  Press(64), LetGo(64);
  Wait(200);
  EXPECT_EQ(Notes().size(), 2u);
  EXPECT_NE(Notes()[0].key, 50);
  // The next is a step of its own.
  transport.Record();
  Press(65), LetGo(65);
  ASSERT_TRUE(Until([&] { return Notes().size() == 3; }));
  session.Undo();
  EXPECT_EQ(Notes().size(), 2u);
}

TEST_F(TransportTest, GoingElsewhereEndsWhatIsHeldThere) {
  transport.SetCountsIn(false);
  transport.Record();
  ASSERT_TRUE(Passes(kBeat));
  Press();
  Wait(200);
  transport.GoTo(100 * kBar);
  EXPECT_TRUE(transport.recording());
  ASSERT_TRUE(Until([&] { return Notes().size() == 1; }));
  EXPECT_LT(Notes()[0].start + Notes()[0].length, 2 * kBar);
}

TEST_F(TransportTest, ALoopIsHeardAgainWithWhatWasPlayedOnIt) {
  transport.SetCountsIn(false);
  session.Edit("a loop", [](auto& song) { song.loop = Loop{0, kBar}; });
  transport.Record();
  ASSERT_TRUE(Passes(kBeat));
  Press();
  Wait(100);
  LetGo();
  ASSERT_TRUE(Until([&] { return Notes().size() == 1; }));
  EXPECT_EQ(session.song().tracks[0].places[0], (project::Place{2, 0, kBar}));
  ASSERT_TRUE(Until([&] { return session.engine().pass() > 0; }));
  session.engine().TakePeak();
  EXPECT_TRUE(Until([&] { return session.engine().TakePeak() > 0.1f; }, 3));
}

TEST_F(TransportTest, FollowsTheTrackThatIsPlayed) {
  session.AddTrack();
  ASSERT_TRUE(Until([&] { return session.playing(); }));
  transport.SetCountsIn(false);
  transport.Record();
  ASSERT_TRUE(Passes(0));
  Press(60), LetGo(60);
  ASSERT_TRUE(Until([&] { return Notes(1).size() == 1; }));
  session.Select(1);
  Press(62), LetGo(62);
  ASSERT_TRUE(Until([&] { return Notes(0).size() == 1; }));
  EXPECT_EQ(Notes(1).size(), 1u);
}

TEST_F(TransportTest, RecordsTheKeyboardOnTheTrackThatIsChosen) {
  const auto plays = [&](size_t track, int key) {
    return Until([&] {
      Strike(key);
      Wait(100);
      return !Notes(track).empty() && Notes(track).back().key == key;
    });
  };
  session.AddTrack();
  ASSERT_TRUE(Until([&] { return session.playing(); }));
  transport.SetCountsIn(false);
  transport.Record();
  ASSERT_TRUE(Passes(0));
  ASSERT_TRUE(plays(1, 60));
  EXPECT_TRUE(Notes(0).empty());
  session.Select(1);
  ASSERT_TRUE(plays(0, 62));
  EXPECT_NE(Notes(1).back().key, 62);
}

TEST_F(TransportTest, CountsInByTheTimeSignature) {
  session.Edit("a waltz", [](auto& song) { song.meters = {{0, 3, 4}}; });
  transport.Record();
  int most = 0;
  ASSERT_TRUE(Until([&] {
    most = std::max(most, transport.count());
    return transport.position() > 0;
  }));
  EXPECT_EQ(most, 3);
}

TEST_F(TransportTest, AnotherSongStartsAtItsStartAndIsNotRecordedOn) {
  transport.SetCountsIn(false);
  transport.Record();
  ASSERT_TRUE(Passes(kBeat));
  Press();
  Wait(200);
  session.New();
  EXPECT_FALSE(transport.playing());
  EXPECT_FALSE(transport.recording());
  EXPECT_EQ(transport.position(), 0);
  EXPECT_TRUE(Notes().empty());
  EXPECT_EQ(session.undoes(), "");
  EXPECT_FALSE(session.changed());
  Wait(200);
  EXPECT_EQ(transport.position(), 0);
}

TEST_F(TransportTest, TheLoopIsTheBarsFromHereUntilThereIsAnother) {
  EXPECT_FALSE(transport.looping());
  transport.GoTo(5 * kBar + 10);
  transport.SetLooping(true);
  EXPECT_TRUE(transport.looping());
  EXPECT_EQ(session.song().loop, (Loop{5 * kBar, 9 * kBar}));
  EXPECT_EQ(session.undoes(), "looping");
  transport.SetLooping(false);
  EXPECT_FALSE(transport.looping());
  EXPECT_EQ(session.song().loop, (Loop{5 * kBar, 9 * kBar}));
  EXPECT_EQ(session.undoes(), "turning the loop off");
  transport.GoTo(0);
  transport.SetLooping(true);
  EXPECT_EQ(session.song().loop, (Loop{5 * kBar, 9 * kBar}));
}

}  // namespace
}  // namespace studio
