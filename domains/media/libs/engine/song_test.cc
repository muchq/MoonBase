// What a rack plays of a song.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <ostream>
#include <thread>
#include <vector>

#include "domains/media/libs/audio/testing/allocations.h"
#include "domains/media/libs/engine/nonblocking.h"
#include "domains/media/libs/engine/rack.h"
#include "domains/media/libs/engine/testing/instrument.h"

namespace engine {
namespace {

constexpr int kRate = 48000, kBlock = 64;
constexpr Tick kBeat = kTicksPerBeat;
constexpr int kBeatSamples = kRate / 2;  // At 120.

struct Heard {
  std::int64_t at;  // In samples from the first block.
  int key;
  bool on;

  bool operator==(const Heard&) const = default;
  friend std::ostream& operator<<(std::ostream& out, const Heard& heard) {
    return out << (heard.on ? "+" : "-") << heard.key << "@" << heard.at;
  }
};

// Writes down what it is told and when, and clicks once for each note.
class Recorder final : public testing::Instrument {
 public:
  Recorder() { heard.reserve(100000), places.reserve(100000); }

  struct Place {
    std::int64_t at;
    double beats, bpm;
    bool playing;
    juce::Optional<juce::AudioPlayHead::LoopPoints> loop;
  };
  std::vector<Heard> heard;
  std::vector<Place> places;  // One for each block.
  int fullest = 0;            // That its events came, in bytes.

  void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override {
    const MayBlock may_block;  // For what the test writes down.
    if (const auto place = getPlayHead() ? getPlayHead()->getPosition() : juce::nullopt)
      places.push_back({played_, place->getPpqPosition().orFallback(-1),
                        place->getBpm().orFallback(-1), place->getIsPlaying(),
                        place->getLoopPoints()});
    fullest = std::max(fullest, midi.data.size());
    for (const auto event : midi) {
      const auto message = event.getMessage();
      if (!message.isNoteOnOrOff()) continue;
      heard.push_back(
          {played_ + event.samplePosition, message.getNoteNumber(), message.isNoteOn()});
      if (message.isNoteOn())
        for (int c = 0; c < 2; ++c)
          audio.addSample(c, event.samplePosition, message.getFloatVelocity());
    }
    played_ += audio.getNumSamples();
  }

  std::vector<std::int64_t> Starts() const {
    std::vector<std::int64_t> starts;
    for (const auto& each : heard)
      if (each.on) starts.push_back(each.at);
    return starts;
  }

 private:
  std::int64_t played_ = 0;
};

// Sounds at the level of the tempo that it is told, as one that keeps time with it would change.
class Follower final : public testing::Instrument {
  void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer&) override {
    const auto bpm = static_cast<float>(getPlayHead()->getPosition()->getBpm().orFallback(0));
    for (int c = 0; c < 2; ++c)
      juce::FloatVectorOperations::fill(audio.getWritePointer(c), bpm, audio.getNumSamples());
  }
};

class SongTest : public ::testing::Test {
 protected:
  SongTest() {
    rack.Prepare(kRate, kBlock);
    rack.Add(1, one);
  }

  std::vector<float> Play(int samples, int block = kBlock) {
    std::vector<float> left(static_cast<size_t>(samples)), right(left);
    for (int at = 0; at < samples; at += block) {
      const std::array out{left.data() + at, right.data() + at};
      rack.Play(out.data(), 2, std::min(block, samples - at), 0.0);
    }
    return left;
  }

  Board board{};
  Rack rack{board};
  Recorder one;
};

TEST_F(SongTest, PlaysNothingUntilItIsStarted) {
  rack.SetNotes(1, {{0, kBeat}});
  Play(kBeatSamples);
  EXPECT_TRUE(one.heard.empty());
  EXPECT_FALSE(one.places.back().playing);
}

TEST_F(SongTest, EachNoteStartsAndEndsOnItsSample) {
  // In any order, two at once, and one that starts as another with its key ends.
  rack.SetNotes(1, {{kBeat, kBeat, 60}, {0, kBeat, 60}, {0, kBeat / 4, 64}, {7, 1, 67}});
  rack.PlaySong(0);
  Play(3 * kBeatSamples);
  EXPECT_EQ(one.heard, (std::vector<Heard>{{0, 60, true},
                                           {0, 64, true},
                                           {175, 67, true},
                                           {200, 67, false},
                                           {6000, 64, false},
                                           {24000, 60, false},
                                           {24000, 60, true},
                                           {48000, 60, false}}));
}

TEST_F(SongTest, FromTheMiddleItHoldsWhatIsHeldThere) {
  rack.SetNotes(1,
                {{0, 4 * kBeat, 60}, {0, kBeat, 61}, {kBeat, kBeat, 62}, {2 * kBeat, kBeat, 64}});
  rack.PlaySong(static_cast<double>(kBeat));
  Play(3 * kBeatSamples + 1);
  EXPECT_EQ(one.heard, (std::vector<Heard>{{0, 60, true},
                                           {0, 62, true},
                                           {24000, 62, false},
                                           {24000, 64, true},
                                           {48000, 64, false},
                                           {72000, 60, false}}));
}

// As if it had played up to there.
TEST_F(SongTest, HoldsOfEachKeyOnlyTheLast) {
  rack.SetNotes(
      1, {{0, 8 * kBeat, 60}, {kBeat, kBeat / 2, 60}, {0, 8 * kBeat, 62}, {kBeat, 2 * kBeat, 62}});
  rack.PlaySong(static_cast<double>(2 * kBeat));
  Play(8 * kBeatSamples);
  EXPECT_EQ(one.heard, (std::vector<Heard>{{0, 62, true}, {24000, 62, false}}));
}

// A synth that plays one note at a time plays the last.
TEST_F(SongTest, HoldsInTheOrderThatTheyBegan) {
  rack.SetNotes(1, {{0, 8 * kBeat, 67}, {kBeat, 8 * kBeat, 62}, {kBeat, 8 * kBeat, 60}});
  rack.PlaySong(static_cast<double>(2 * kBeat));
  Play(kBlock);
  EXPECT_EQ(one.heard, (std::vector<Heard>{{0, 67, true}, {0, 62, true}, {0, 60, true}}));
}

TEST_F(SongTest, HoldsNoKeyThatIsPlayedAgainJustThere) {
  rack.SetNotes(1,
                {{0, 4 * kBeat, 60}, {kBeat, kBeat, 60}, {0, 4 * kBeat, 62}, {kBeat + 7, 1, 62}});
  rack.PlaySong(static_cast<double>(kBeat));
  Play(kBlock);
  EXPECT_EQ(one.heard, (std::vector<Heard>{{0, 62, true}, {0, 60, true}}));
}

TEST_F(SongTest, ALoopHoldsWhatIsHeldAtItsStartEachTime) {
  rack.SetTimeline({.tempo = {}, .loop = Loop{kBeat, 2 * kBeat}});
  rack.SetNotes(1, {{0, 3 * kBeat / 2, 60}, {0, 4 * kBeat, 62}});
  rack.PlaySong(static_cast<double>(kBeat));
  Play(2 * kBeatSamples);
  EXPECT_EQ(one.heard, (std::vector<Heard>{{0, 60, true},
                                           {0, 62, true},
                                           {12000, 60, false},
                                           {24000, 62, false},
                                           {24000, 60, true},
                                           {24000, 62, true},
                                           {36000, 60, false}}));
}

TEST_F(SongTest, HoldsNothingUntilItHasCountedIn) {
  rack.SetNotes(1, {{0, 8 * kBeat, 60}});
  rack.PlaySong(static_cast<double>(4 * kBeat), true);
  Play(4 * kBeatSamples + kBlock);
  EXPECT_EQ(one.heard, (std::vector<Heard>{{4 * kBeatSamples, 60, true}}));
}

TEST_F(SongTest, HoldsEveryKeyAtOnceWithoutAllocatingAndNoneStick) {
  std::vector<Note> notes;
  for (int key = 0; key < 128; ++key)
    notes.push_back({0, 8 * kBeat, static_cast<std::uint8_t>(key)});
  rack.SetNotes(1, notes);
  rack.SetTimeline({.tempo = {}, .loop = Loop{kBeat, kBeat + 64}});
  rack.PlaySong(static_cast<double>(kBeat));
  std::array<std::array<float, kBlock>, 2> audio;
  const std::array out{audio[0].data(), audio[1].data()};
  const auto play = [&](int blocks) {
    return audio::testing::AllocationsIn([&] {
      for (int i = 0; i < blocks; ++i) rack.Play(out.data(), 2, kBlock, 0.0);
    });
  };
  EXPECT_EQ(play(1), 0);
  EXPECT_EQ(one.Starts().size(), 128u);
  // And however much comes from outside just as it goes round.
  for (int i = 0; i < 100; ++i) {
    for (int each = 0; each < 5000; ++each)
      rack.Send(1, juce::MidiMessage::controllerEvent(1, 1, each % 128));
    EXPECT_EQ(play(1), 0);
  }
  EXPECT_LE(one.fullest, NotePlayer::kRoom);
  rack.StopSong();
  play(1);
  std::array<bool, 128> held{};
  for (const auto& each : one.heard) held[static_cast<size_t>(each.key)] = each.on;
  EXPECT_TRUE(std::ranges::none_of(held, std::identity()));
}

TEST_F(SongTest, LandsOnItsSampleAcrossTempoChanges) {
  rack.SetTimeline({.tempo = {{0, 60}, {kBeat, 120}, {2 * kBeat, 240}}});
  rack.SetNotes(1, {{0, 1}, {kBeat, 1}, {2 * kBeat, 1}, {3 * kBeat, 1}});
  rack.PlaySong(0);
  Play(2 * kRate);
  EXPECT_EQ(one.Starts(), (std::vector<std::int64_t>{0, 48000, 72000, 84000}));
}

// 170 has beats that aren't a whole number of samples. An error in each would add up.
TEST_F(SongTest, NeverDriftsHoweverLongItLoops) {
  rack.SetTimeline({.tempo = {{0, 170}}, .loop = Loop{kBeat, 2 * kBeat}});
  rack.SetNotes(1, {{kBeat, kBeat / 2}});
  rack.PlaySong(static_cast<double>(kBeat));
  Play(120 * kRate);
  const auto starts = one.Starts();
  ASSERT_EQ(starts.size(), 340u);
  for (size_t i = 0; i < starts.size(); ++i)
    EXPECT_NEAR(static_cast<double>(starts[i]), static_cast<double>(i) * 60.0 / 170 * kRate, 1.0);
}

TEST_F(SongTest, ALoopEndsWhatStillSounds) {
  rack.SetTimeline({.tempo = {}, .loop = Loop{0, kBeat}});
  // The second starts just as the loop ends, so it never plays.
  rack.SetNotes(1, {{kBeat / 2, 4 * kBeat, 60}, {kBeat, kBeat, 62}});
  rack.PlaySong(0);
  Play(2 * kBeatSamples + 1);
  EXPECT_EQ(one.heard,
            (std::vector<Heard>{
                {12000, 60, true}, {24000, 60, false}, {36000, 60, true}, {48000, 60, false}}));
}

TEST_F(SongTest, PlaysOnFromBeyondTheLoop) {
  rack.SetTimeline({.tempo = {}, .loop = Loop{0, kBeat}});
  rack.SetNotes(1, {{0, 1}, {3 * kBeat, 1}});
  rack.PlaySong(static_cast<double>(2 * kBeat));
  Play(2 * kBeatSamples);
  EXPECT_EQ(one.Starts(), (std::vector<std::int64_t>{kBeatSamples}));
}

TEST_F(SongTest, ALoopOfNoLengthIsNone) {
  rack.SetNotes(1, {{kBeat, 1}});
  for (const Loop loop : {Loop{0, 0}, Loop{0, 1}, Loop{kBeat, 0}, Loop{-1000, 1}}) {
    one.heard.clear();
    rack.SetTimeline({.tempo = {}, .loop = loop});
    rack.PlaySong(0);
    Play(kBeatSamples + kBlock);
    EXPECT_EQ(one.Starts().size(), 1u);
  }
}

TEST_F(SongTest, StoppingEndsWhatSoundsAndKeepsThePlace) {
  rack.SetNotes(1, {{0, 4 * kBeat}});
  rack.PlaySong(0);
  Play(kBeatSamples);
  rack.StopSong();
  Play(kBeatSamples);
  EXPECT_EQ(one.heard, (std::vector<Heard>{{0, 60, true}, {kBeatSamples, 60, false}}));
  EXPECT_NEAR(board.position, kBeat, 1e-6);
  EXPECT_FALSE(one.places.back().playing);
}

TEST_F(SongTest, StartingAgainElsewhereEndsWhatSounds) {
  rack.SetNotes(1, {{0, 4 * kBeat, 60}, {8 * kBeat, kBeat, 62}});
  rack.PlaySong(0);
  Play(kBlock);
  rack.PlaySong(static_cast<double>(8 * kBeat));
  Play(kBlock);
  EXPECT_EQ(one.heard,
            (std::vector<Heard>{{0, 60, true}, {kBlock, 60, false}, {kBlock, 62, true}}));
}

TEST_F(SongTest, AnEditIsHeardAtOnceAndTouchesNothingElse) {
  const Note stays{0, 4 * kBeat, 60}, goes{0, 4 * kBeat, 62}, shrinks{0, 4 * kBeat, 64};
  rack.SetNotes(1, {stays, goes, shrinks});
  rack.PlaySong(0);
  Play(kBeatSamples);
  one.heard.clear();
  // One that would have begun already isn't played late.
  rack.SetNotes(1, {stays, {0, 2 * kBeat, 64}, {0, 4 * kBeat, 65}, {3 * kBeat, kBeat, 67}});
  Play(3 * kBeatSamples + 1);
  EXPECT_EQ(one.heard, (std::vector<Heard>{{24000, 62, false},
                                           {48000, 64, false},
                                           {72000, 67, true},
                                           {96000, 60, false},
                                           {96000, 67, false}}));
}

TEST_F(SongTest, AnotherTempoKeepsThePlaceInTheSong) {
  rack.SetNotes(1, {{0, 2 * kBeat, 60}, {kBeat, kBeat, 62}});
  rack.PlaySong(0);
  Play(kBeatSamples / 2);
  rack.SetTimeline({.tempo = {{0, 60}}});
  Play(2 * kBeatSamples + kBeatSamples + 1);
  EXPECT_EQ(one.heard,
            (std::vector<Heard>{
                {0, 60, true}, {36000, 62, true}, {84000, 60, false}, {84000, 62, false}}));
}

TEST_F(SongTest, ANoteThatIsReplacedByOneThatWouldHaveBegunEnds) {
  rack.SetNotes(1, {{0, 4 * kBeat, 60}});
  rack.PlaySong(0);
  Play(kBeatSamples);
  rack.SetNotes(1, {{kBeat / 2, 4 * kBeat, 60}});
  Play(5 * kBeatSamples);
  EXPECT_EQ(one.heard, (std::vector<Heard>{{0, 60, true}, {kBeatSamples, 60, false}}));
}

TEST_F(SongTest, ANoteGoesOnThoughOneWithItsKeyIsPutAfterItsStart) {
  rack.SetNotes(1, {{0, 4 * kBeat, 60}});
  rack.PlaySong(0);
  Play(kBeatSamples);
  rack.SetNotes(1, {{0, 4 * kBeat, 60}, {kBeat / 2, kBeat / 4, 60}});
  Play(4 * kBeatSamples);
  EXPECT_EQ(one.heard, (std::vector<Heard>{{0, 60, true}, {4 * kBeatSamples, 60, false}}));
}

TEST_F(SongTest, TellsPluginsAnotherTempoOnItsSample) {
  Follower follower;
  rack.Add(2, follower);
  rack.SetTimeline({.tempo = {{0, 120}, {1, 60}}});
  rack.PlaySong(0);
  const auto left = Play(kBlock);
  for (size_t i = 0; i < left.size(); ++i) EXPECT_EQ(left[i], i < 25 ? 120 : 60) << i;
  rack.Remove(2);
}

// Wherever the tempo changes, each note plays once.
TEST_F(SongTest, NoNoteIsLostOrPlayedTwiceAsTheTempoChanges) {
  std::vector<Note> notes;
  for (int i = 0; i < 2000; ++i) notes.push_back({i * 7, 7, static_cast<std::uint8_t>(i % 100)});
  rack.SetNotes(1, notes);
  rack.PlaySong(0);
  for (int i = 0; i < 30000 && board.position < 2000 * 7; ++i) {
    rack.SetTimeline({.tempo = {{0, 100.0 + i * 37 % 91}}});
    Play(31, 31);
  }
  std::vector<int> keys;
  for (const auto& each : one.heard)
    if (each.on) keys.push_back(each.key);
  ASSERT_EQ(keys.size(), notes.size());
  for (size_t i = 0; i < keys.size(); ++i) ASSERT_EQ(keys[i], notes[i].key) << i;
}

TEST_F(SongTest, ANoteOverOneWithItsKeyStartsItAgainAndNothingSticks) {
  rack.SetNotes(1, {{0, 4 * kBeat, 60}, {kBeat, kBeat, 60}});
  rack.PlaySong(0);
  Play(5 * kBeatSamples);
  EXPECT_EQ(one.heard,
            (std::vector<Heard>{
                {0, 60, true}, {24000, 60, false}, {24000, 60, true}, {48000, 60, false}}));
}

TEST_F(SongTest, EvenANoteOfNoLengthEnds) {
  rack.SetNotes(1, {{0, 0, 60}, {kBeat, -5, 62}});
  rack.PlaySong(0);
  Play(2 * kBeatSamples);
  EXPECT_EQ(one.heard, (std::vector<Heard>{
                           {0, 60, true}, {1, 60, false}, {24000, 62, true}, {24001, 62, false}}));
}

TEST_F(SongTest, LeavesOutWhatNoKeyboardCouldPlay) {
  rack.SetNotes(1, {{0, kBeat, 200}, {0, kBeat, 60, 0}, {0, kBeat, 62, 200}, {-9, kBeat, 64}});
  rack.PlaySong(0);
  Play(kBlock);
  EXPECT_TRUE(one.heard.empty());
}

TEST_F(SongTest, TellsPluginsWhereItIs) {
  // The loop ends within a block.
  const double loop = 1.5 + 0.5 / 960;
  rack.SetTimeline({.tempo = {{0, 60}, {kBeat, 120}}, .loop = Loop{0, 2 * kBeat + 1}});
  rack.PlaySong(0);
  Play(kRate * 2);
  EXPECT_EQ(one.places.size(), 2 * kRate / kBlock + 1);
  // Each block's place is that of its first sample, also after the loop has gone round.
  for (const auto& place : one.places) {
    const double seconds = std::fmod(static_cast<double>(place.at) / kRate, loop);
    EXPECT_NEAR(place.beats, seconds < 1 ? seconds : 1 + (seconds - 1) * 2, 1e-6) << place.at;
    EXPECT_EQ(place.bpm, seconds < 1 ? 60 : 120) << place.at;
    EXPECT_TRUE(place.playing);
    ASSERT_TRUE(place.loop);
    EXPECT_EQ(place.loop->ppqStart, 0);
    EXPECT_EQ(place.loop->ppqEnd, 2 + 1.0 / 960);
  }
  rack.SetTimeline({});
  Play(kBlock);
  EXPECT_FALSE(one.places.back().loop);
}

// A block can end a part of a sample past a note that is still to come.
TEST_F(SongTest, GoesOnFromWhereItStoppedWithoutLosingANote) {
  constexpr int kOddRate = 44100;
  rack.Prepare(kOddRate, kBlock);
  for (Tick at = 1; at < 200; ++at) {
    const auto sample = std::llround(static_cast<double>(at) / (2 * kBeat) * kOddRate);
    one.heard.clear();
    rack.SetNotes(1, {{at, 0}});
    rack.PlaySong(0);
    Play(static_cast<int>(sample));
    EXPECT_TRUE(one.Starts().empty());
    rack.StopSong();
    Play(kBlock);
    rack.PlaySong(board.position);
    Play(1);
    rack.StopSong();
    Play(kBlock);
    rack.PlaySong(board.position);
    Play(kBlock);
    EXPECT_EQ(one.Starts().size(), 1u) << at;
  }
}

TEST_F(SongTest, StoppingBeforeItBeganStaysWhereItWasToldToPlay) {
  rack.PlaySong(0);
  Play(kBlock);
  rack.PlaySong(static_cast<double>(8 * kBeat));
  rack.StopSong();
  Play(kBlock);
  EXPECT_EQ(board.position, static_cast<double>(8 * kBeat));
  EXPECT_EQ(board.told, 3);
}

TEST_F(SongTest, GoesRoundFromLessThanASampleBeforeTheEndOfTheLoop) {
  rack.SetNotes(1, {{0, 1}});
  rack.SetTimeline({.tempo = {}, .loop = Loop{0, kBeat}});
  rack.PlaySong(static_cast<double>(kBeat) - 0.01);
  Play(kBlock);
  EXPECT_EQ(one.Starts().size(), 1u);

  one.heard.clear();
  rack.SetTimeline({.tempo = {{0, 60}}, .loop = Loop{0, kBeat}});
  rack.PlaySong(1);
  Play(kRate - kRate / 960 - 1);
  rack.SetTimeline({.tempo = {{0, 240}}, .loop = Loop{0, kBeat}});
  Play(kBlock);
  EXPECT_EQ(one.Starts().size(), 1u);
}

TEST_F(SongTest, AKeyPressedAsTheSongStopsSoundsOn) {
  rack.SetNotes(1, {{0, 4 * kBeat, 60}});
  rack.PlaySong(0);
  Play(kBlock);
  one.heard.clear();
  rack.StopSong();
  rack.Send(1, juce::MidiMessage::noteOn(1, 60, juce::uint8{100}));
  Play(kBlock);
  ASSERT_EQ(one.heard.size(), 2u);
  EXPECT_TRUE(one.heard.back().on);
}

TEST_F(SongTest, PlaysNotesAsFarAwayAsThereCanBe) {
  constexpr Tick kLast = std::numeric_limits<Tick>::max();
  rack.SetNotes(1, {{0, kLast, 60}, {kLast / 2, 1, 62}, {kLast, 1, 64}});
  rack.PlaySong(0);
  Play(2 * kBeatSamples);
  EXPECT_EQ(one.heard, (std::vector<Heard>{{0, 60, true}}));
}

// The app has to be heard, whatever the audio thread is stuck in.
TEST_F(SongTest, IsToldWhatToPlayWhileAPluginHangs) {
  struct : testing::Instrument {
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override {
      hangs = true;
      const MayBlock may_block;  // As that is what it is for.
      while (!released) std::this_thread::yield();
    }
    std::atomic<bool> hangs = false, released = false;
  } hanging;
  rack.Add(2, hanging);
  std::thread audio([&] { Play(kBlock); });
  while (!hanging.hangs) std::this_thread::yield();
  std::atomic<bool> told = false;
  std::thread telling([&] {
    rack.SetNotes(1, {{0, 1}});
    rack.SetMix(1, {.volume = -20.0});
    rack.SetTimeline({.tempo = {{0, 60}}});
    rack.PlaySong(0);
    rack.StopSong();
    told = true;
  });
  for (int i = 0; i < 200 && !told; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
  EXPECT_TRUE(told);
  hanging.released = true;
  telling.join();
  audio.join();
  rack.Remove(2);
}

TEST_F(SongTest, AKeyLetGoAsTheSongStartsEndsNothingThatIsHeldThere) {
  rack.SetNotes(1, {{0, 4 * kBeat, 60}});
  rack.Send(1, juce::MidiMessage::noteOff(1, 60));
  rack.PlaySong(static_cast<double>(kBeat));
  Play(kBlock);
  EXPECT_EQ(one.heard, (std::vector<Heard>{{0, 60, false}, {0, 60, true}}));
}

// All tracks do so in one block when the tempo changes, or the song jumps.
TEST_F(SongTest, AnEditOrAJumpTakesNoLongerFarIntoALongSong) {
  std::vector<Note> notes;
  for (int i = 0; i < 2'000'000; ++i) notes.push_back({i, 1, static_cast<std::uint8_t>(i % 100)});
  notes.push_back({0, 4'000'000, 120});
  const TempoMap tempo;
  const auto cues = Compile(notes, tempo);
  Clock clock(kRate);
  clock.Start(tempo, 0);
  NotePlayer player;
  juce::MidiBuffer out;
  out.ensureSize(NotePlayer::kRoom);
  player.Play(cues, clock, 1, out);
  clock.Advance(tempo, 1'900'000 * 25);
  auto quickest = std::chrono::steady_clock::duration::max();
  for (int i = 0; i < 10; ++i) {
    const auto start = std::chrono::steady_clock::now();
    player.Follow(cues, clock, out);
    quickest = std::min(quickest, std::chrono::steady_clock::now() - start);
  }
  EXPECT_LT(quickest, std::chrono::microseconds(500));

  quickest = std::chrono::steady_clock::duration::max();
  for (int i = 0; i < 10; ++i) {
    player.LetGo(out);
    out.clear();
    const auto start = std::chrono::steady_clock::now();
    player.Hold(cues, clock, out);
    quickest = std::min(quickest, std::chrono::steady_clock::now() - start);
    EXPECT_FALSE(out.isEmpty());
  }
  EXPECT_LT(quickest, std::chrono::microseconds(500));
}

// As JUCE does with an Audio Unit that sends MIDI of its own.
TEST_F(SongTest, StopsAllocatingEvenIfAPluginTakesTheBufferOfItsEvents) {
  struct : testing::Instrument {
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer& midi) override {
      midi.swapWith(own);
    }
    juce::MidiBuffer own;
  } taking;
  rack.Add(2, taking);
  std::vector<Note> notes;
  for (int i = 0; i < 100; ++i) notes.push_back({kBeat, 1, static_cast<std::uint8_t>(i)});
  rack.SetNotes(2, notes);
  rack.PlaySong(0);
  std::array<std::array<float, kBlock>, 2> audio;
  const std::array out{audio[0].data(), audio[1].data()};
  for (int i = 0; i < 3; ++i) rack.Play(out.data(), 2, kBlock, 0.0);
  EXPECT_EQ(audio::testing::AllocationsIn([&] {
              for (int i = 0; i < 500; ++i) rack.Play(out.data(), 2, kBlock, 0.0);
            }),
            0);
  rack.Remove(2);
}

TEST_F(SongTest, KeysPlayAlongAndStoppingLeavesThemHeld) {
  rack.SetNotes(1, {{0, 4 * kBeat, 60}});
  rack.PlaySong(0);
  rack.Send(1, juce::MidiMessage::noteOn(1, 72, juce::uint8{100}));
  Play(kBlock);
  rack.StopSong();
  Play(kBlock);
  EXPECT_EQ(one.heard, (std::vector<Heard>{{0, 72, true}, {0, 60, true}, {kBlock, 60, false}}));
}

TEST_F(SongTest, ANewSampleRateKeepsThePlace) {
  rack.SetNotes(1, {{kBeat, 1}});
  rack.PlaySong(0);
  Play(kBeatSamples / 2);
  rack.Prepare(2 * kRate, kBlock);
  Play(2 * kBeatSamples);
  EXPECT_EQ(one.Starts(), (std::vector<std::int64_t>{kBeatSamples / 2 + kBeatSamples}));
}

// The sound output has ended every note as it began again. Another end would cut off a key.
TEST_F(SongTest, EndsNoNoteTwiceWhenTheOutputChanges) {
  rack.SetNotes(1, {{0, kBeat, 60}});
  rack.PlaySong(0);
  Play(kBlock);
  rack.Prepare(kRate, kBlock);
  one.heard.clear();
  Play(2 * kBeatSamples);
  EXPECT_TRUE(one.heard.empty());
}

// So an offline render has the samples that were heard.
TEST_F(SongTest, SoundsTheSameInBlocksOfAnySize) {
  const Timeline timeline{.tempo = {{0, 133}, {1, 150}, {kBeat, 97.3}, {3 * kBeat, 171}},
                          .loop = Loop{kBeat / 3, 5 * kBeat}};
  std::vector<Note> notes;
  for (int i = 0; i < 300; ++i)
    notes.push_back({i * 17, 5 + i % 40, static_cast<std::uint8_t>(40 + i * 7 % 50),
                     static_cast<std::uint8_t>(1 + i % 127)});
  std::vector<float> first;
  std::vector<Heard> heard;
  for (const int block : {kBlock, 1, 37, 480, 4096}) {
    Board other_board{};
    Rack other(other_board);
    Recorder recorder;
    Follower follower;
    other.Prepare(kRate, std::min(block, 512));
    other.Add(1, recorder);
    other.Add(2, follower);
    other.SetTimeline(timeline);
    other.SetNotes(1, notes);
    other.PlaySong(0);
    std::vector<float> left(10 * kRate), right(left);
    for (int at = 0; at < 10 * kRate; at += block) {
      const std::array out{left.data() + at, right.data() + at};
      other.Play(out.data(), 2, std::min(block, 10 * kRate - at), 0.0);
    }
    if (first.empty()) first = left, heard = recorder.heard;
    EXPECT_GT(heard.size(), 600u);
    EXPECT_TRUE(left == first) << block;
    EXPECT_EQ(recorder.heard, heard) << block;
  }
}

TEST_F(SongTest, NothingElseIsDisturbedAsTracksComeAndGo) {
  rack.SetNotes(1, {{0, 8 * kBeat, 60}});
  rack.PlaySong(0);
  Play(kBlock);
  Recorder two;
  rack.Add(2, two);
  rack.SetNotes(2, {{kBeat, kBeat, 62}});
  Play(kBeatSamples);
  rack.Remove(2);
  Play(kBlock);
  EXPECT_EQ(one.heard, (std::vector<Heard>{{0, 60, true}}));
  EXPECT_EQ(two.heard, (std::vector<Heard>{{kBeatSamples - kBlock, 62, true}}));
  EXPECT_EQ(two.getPlayHead(), nullptr);
}

TEST_F(SongTest, KeepsNotesForOneThatIsStillLoading) {
  Recorder two;
  rack.SetNotes(2, {{0, kBeat, 62}});
  rack.Add(2, two);
  rack.PlaySong(0);
  Play(kBlock);
  EXPECT_EQ(two.heard, (std::vector<Heard>{{0, 62, true}}));
  rack.Remove(2);
  two.heard.clear();
  rack.Add(2, two);  // Its notes went with it.
  rack.PlaySong(0);
  Play(kBlock);
  EXPECT_TRUE(two.heard.empty());
  rack.Remove(2);
  // Nor are they kept if it never loaded.
  rack.SetNotes(2, {{0, kBeat, 62}});
  rack.Remove(2);
  rack.Add(2, two);
  rack.PlaySong(0);
  Play(kBlock);
  EXPECT_TRUE(two.heard.empty());
  rack.Remove(2);
}

// For the thread sanitizer.
TEST_F(SongTest, IsToldWhatToPlayWhileItPlaysAndPluginsLoad) {
  std::atomic<bool> done = false;
  std::thread audio([&] {
    while (!done) Play(kBlock);
  });
  std::thread telling([&] {
    for (int i = 0; i < 300; ++i) {
      rack.SetNotes(1 + i % 2, {{0, i % 7 * kBeat, 60}});
      rack.SetTimeline({.tempo = {{0, 100.0 + i % 5}}, .loop = Loop{0, kBeat}});
      i % 3 == 0 ? rack.StopSong() : rack.PlaySong(i);
    }
  });
  for (int i = 0; i < 100; ++i) {
    Recorder two;
    rack.Add(2, two);
    std::this_thread::yield();
    rack.Remove(2);
  }
  telling.join();
  done = true;
  audio.join();
}

TEST_F(SongTest, NothingAllocatesHoweverManyNotesThereAreAndNoneStick) {
  std::vector<Note> notes;
  for (int i = 0; i < 20000; ++i)
    notes.push_back({i / 5000, 1 + i % 3, static_cast<std::uint8_t>(i % 128)});
  rack.SetNotes(1, notes);
  rack.SetTimeline({.tempo = {}, .loop = Loop{0, kBeat / 8}, .metronome = true});
  rack.PlaySong(0);
  for (int i = 0; i < 5000; ++i) rack.Send(1, juce::MidiMessage::controllerEvent(1, 1, i % 128));
  std::array<std::array<float, kBlock>, 2> audio;
  const std::array out{audio[0].data(), audio[1].data()};
  EXPECT_EQ(audio::testing::AllocationsIn([&] {
              for (int i = 0; i < 500; ++i) rack.Play(out.data(), 2, kBlock, 0.0);
            }),
            0);
  EXPECT_LE(one.fullest, NotePlayer::kRoom);
  rack.StopSong();
  Play(kBlock);
  std::array<bool, 128> held{};
  for (const auto& each : one.heard) held[static_cast<size_t>(each.key)] = each.on;
  EXPECT_TRUE(std::ranges::none_of(held, std::identity()));
  EXPECT_GT(one.heard.size(), 1000u);
}

// The samples that clicks begin on, and whether each is the first of a bar.
struct Clicks {
  std::vector<std::int64_t> all, first;
  bool operator==(const Clicks&) const = default;
};
Clicks ClicksIn(const std::vector<float>& audio) {
  Clicks clicks;
  int quiet = 1000;
  for (size_t i = 0; i < audio.size(); ++i) {
    if (audio[i] == 0.0f) {
      ++quiet;
      continue;
    }
    // Each begins at a zero, so one before what is first heard. The first of a bar is higher, and
    // so rises faster.
    if (quiet > 100) {
      clicks.all.push_back(static_cast<std::int64_t>(i) - 1);
      if (audio[i] > 0.07f) clicks.first.push_back(clicks.all.back());
    }
    quiet = 0;
  }
  return clicks;
}

TEST_F(SongTest, TheMetronomeClicksOnEachBeatOfTheBar) {
  rack.SetTimeline({.meters = {{0, 3, 4}}, .metronome = true});
  EXPECT_EQ(ClicksIn(Play(kRate)), Clicks());  // Only while the song plays.
  rack.PlaySong(0);
  EXPECT_EQ(ClicksIn(Play(2 * kRate + 100)), (Clicks{{0, 24000, 48000, 72000, 96000}, {0, 72000}}));
}

TEST_F(SongTest, TheMetronomeKeepsToTempoTimeSignatureAndLoop) {
  // Two bars of 6/8 at 60, where an eighth is 24,000 samples, then 2/4 at 120.
  rack.SetTimeline({.tempo = {{0, 60}, {6 * kBeat, 120}},
                    .meters = {{0, 6, 8}, {6 * kBeat, 2, 4}},
                    .metronome = true});
  rack.PlaySong(static_cast<double>(5 * kBeat));
  EXPECT_EQ(ClicksIn(Play(48000 + 3 * 24000)),
            (Clicks{{0, 24000, 48000, 72000, 96000}, {48000, 96000}}));
  rack.SetTimeline({.loop = Loop{0, kBeat + kBeat / 2}, .metronome = true});
  rack.PlaySong(0);
  EXPECT_EQ(ClicksIn(Play(80000)), (Clicks{{0, 24000, 36000, 60000, 72000}, {0, 36000, 72000}}));
}

TEST_F(SongTest, TheMetronomeIsTheSameInBlocksOfAnySize) {
  rack.SetTimeline({.tempo = {{0, 170}}, .metronome = true});
  rack.PlaySong(0);
  const auto once = Play(kRate);
  for (const int block : {1, 7, 64, 480}) {
    rack.PlaySong(0);
    EXPECT_EQ(Play(kRate, block), once) << block;
  }
}

TEST_F(SongTest, CountsABarInBeforeItBegins) {
  rack.SetNotes(1, {{kBeat, kBeat}});
  rack.SetTimeline({.meters = {{0, 3, 4}}});
  rack.PlaySong(static_cast<double>(kBeat), true);
  const auto clicks = ClicksIn(Play(3 * kBeatSamples));
  EXPECT_EQ(clicks, (Clicks{{0, 24000, 48000}, {0}}));
  EXPECT_TRUE(one.heard.empty());
  EXPECT_FALSE(one.places.back().playing);
  EXPECT_EQ(board.position, kBeat);
  Play(kBeatSamples);
  EXPECT_EQ(one.Starts(), std::vector<std::int64_t>{3 * kBeatSamples});
}

TEST_F(SongTest, StoppingAsItCountsInOrStartingWithoutEndsTheCount) {
  rack.PlaySong(0, true);
  Play(kBeatSamples / 2);
  rack.StopSong();
  EXPECT_EQ(ClicksIn(Play(4 * kBeatSamples)), Clicks());
  rack.PlaySong(0, true);
  Play(kBeatSamples / 2);
  rack.SetNotes(1, {{0, kBeat}});
  rack.PlaySong(0);
  Play(kBlock);
  EXPECT_EQ(one.heard.size(), 1u);
}

TEST_F(SongTest, TheMetronomeSoundsOnTopOfWhatPlaysOnBothSides) {
  Follower follower;
  rack.Add(2, follower);
  for (const bool count : {false, true}) {
    rack.SetTimeline({.metronome = !count});
    rack.PlaySong(0, count);
    std::array<std::vector<float>, 2> a{std::vector<float>(kBlock, 9.f),
                                        std::vector<float>(kBlock, 9.f)};
    const std::array out{a[0].data(), a[1].data()};
    rack.Play(out.data(), 2, kBlock, 0.0);
    EXPECT_EQ(a[0], a[1]);
    EXPECT_EQ(a[0][0], 120.f);
    EXPECT_GT(a[0][5], 120.1f);
  }
  rack.Remove(2);
}

TEST_F(SongTest, AClickFadesAway) {
  rack.SetTimeline({.metronome = true});
  rack.PlaySong(0);
  auto click = Play(kBeatSamples);
  while (!click.empty() && click.back() == 0.0f) click.pop_back();
  ASSERT_GT(click.size(), 1000u);
  EXPECT_LT(*std::max_element(click.end() - 100, click.end()), 0.01f);
}

TEST_F(SongTest, CountsInByWhatIsThereAndBeginsOnItsSample) {
  rack.SetNotes(1, {{kBeat, kBeat}});
  rack.SetTimeline(
      {.tempo = {{0, 60}, {kBeat, 170}}, .meters = {{0, 4, 4}, {kBeat, 6, 8}}, .metronome = true});
  rack.PlaySong(static_cast<double>(kBeat), true);
  const auto c = ClicksIn(Play(50800));
  EXPECT_EQ(c, (Clicks{{0, 8471, 16942, 25412, 33883, 42354}, {0}}));
  Play(500);
  EXPECT_EQ(one.Starts(), std::vector<std::int64_t>{50824});
}

TEST_F(SongTest, CountsInJustBeforeALoopEnds) {
  rack.Prepare(kRate, 512);
  rack.SetNotes(1, {{0, 1}, {kBeat - 2, 1}});
  rack.SetTimeline({.loop = Loop{0, kBeat}});
  rack.PlaySong(static_cast<double>(kBeat - 2), true);
  Play(96000 + 512, 512);
  EXPECT_EQ(one.Starts(), (std::vector<std::int64_t>{96000, 96050}));
}

TEST_F(SongTest, SaysHowManyBeatsAreLeftOfTheCount) {
  rack.PlaySong(0, true);
  for (int beat = 4; beat > 0; --beat) {
    Play(kBlock);
    EXPECT_EQ(board.count, beat);
    Play(kBeatSamples - kBlock);
  }
  EXPECT_EQ(board.count, 0);
  rack.PlaySong(0, true);
  Play(kBlock);
  rack.StopSong();
  Play(kBlock);
  EXPECT_EQ(board.count, 0);
}

TEST_F(SongTest, ANewSampleRateKeepsTheCount) {
  rack.PlaySong(0, true);
  rack.SetNotes(1, {{0, kBeat}});
  Play(kBeatSamples);
  rack.Prepare(2 * kRate, kBlock);
  Play(0);
  one.heard.clear();  // What got it ready.
  EXPECT_EQ(ClicksIn(Play(3 * 2 * kBeatSamples)).all, (std::vector<std::int64_t>{0, 48000, 96000}));
  EXPECT_TRUE(one.heard.empty());
  Play(kBlock);
  EXPECT_EQ(one.heard.size(), 1u);
}

TEST_F(SongTest, AnotherTempoAsItCountsInLeavesTheCountAlone) {
  rack.PlaySong(0, true);
  Play(kBeatSamples);
  rack.SetTimeline({.tempo = {{0, 240}}, .meters = {{0, 3, 4}}});
  EXPECT_EQ(ClicksIn(Play(3 * kBeatSamples)).all, (std::vector<std::int64_t>{0, 24000, 48000}));
  EXPECT_EQ(board.count, 0);
}

// Plays blocks a block's time apart, as a sound card would, and strikes keys at times of its own.
class CaptureTest : public SongTest {
 protected:
  static constexpr double kSample = 1.0 / kRate;

  // `samples` after the first block was asked for.
  void Strike(std::int64_t samples, bool on = true, int number = 1) {
    rack.Send(number, (on ? juce::MidiMessage::noteOn(1, 60, juce::uint8{100})
                          : juce::MidiMessage::noteOff(1, 60))
                          .withTimeStamp((static_cast<double>(samples) + 0.1) * kSample));
  }
  // Until the block that begins with this one has been asked for.
  void PlayTo(std::int64_t samples) {
    std::array<float, kBlock> side;
    const std::array out{side.data(), side.data()};
    for (; asked_ <= samples; asked_ += kBlock)
      rack.Play(out.data(), 2, kBlock, static_cast<double>(asked_) * kSample);
  }
  static std::int64_t Samples(double ticks) {
    return std::llround(ticks * kBeatSamples / static_cast<double>(kBeat));
  }
  std::vector<Played> Captured() {
    std::vector<Played> all;
    board.played.Take([&](const Played& played) { all.push_back(played); });
    return all;
  }

  // For this long nothing is asked for.
  void Stall(std::int64_t samples) { asked_ += samples; }

 private:
  std::int64_t asked_ = 0;
};

// What someone plays along to was asked for before it came out of the speakers.
TEST_F(CaptureTest, AKeyIsWhereTheSongWasHeardWhenItWasPressed) {
  rack.PlaySong(0);
  PlayTo(6400);
  Strike(6410);
  PlayTo(6464);
  const auto all = Captured();
  ASSERT_EQ(all.size(), 1u);
  EXPECT_EQ(Samples(all[0].tick), 6410);
  EXPECT_EQ(all[0].plugin, 1);
  EXPECT_EQ(all[0].data[1], 60);
}

TEST_F(CaptureTest, TheOutputsOwnDelayIsTakenOffToo) {
  rack.Prepare(kRate, kBlock, 480);
  rack.PlaySong(0);
  PlayTo(6400);
  Strike(6410);
  PlayTo(6464);
  const auto all = Captured();
  ASSERT_EQ(all.size(), 1u);
  EXPECT_EQ(Samples(all[0].tick), 6410 - 480);
}

TEST_F(CaptureTest, OnlyWhatIsPlayedByHandWhileTheSongPlays) {
  rack.SetNotes(1, {{0, kBeat}});
  PlayTo(640);
  Strike(650);
  PlayTo(704);
  EXPECT_TRUE(Captured().empty());
  rack.PlaySong(0);
  PlayTo(6400);
  EXPECT_TRUE(Captured().empty());
  rack.StopSong();
  PlayTo(6464);
  Strike(6470);
  PlayTo(6528);
  EXPECT_TRUE(Captured().empty());
}

// Heard just before the loop went round, though the engine was past that by then.
TEST_F(CaptureTest, KnowsWhichTimeRoundItWas) {
  rack.Prepare(kRate, kBlock, 480);
  rack.SetTimeline({.loop = Loop{kBeat, 2 * kBeat}});
  rack.PlaySong(static_cast<double>(kBeat));
  PlayTo(24320);
  Strike(24330);  // 23,850 of 24,000 as it was heard.
  PlayTo(24960);
  Strike(24970);
  PlayTo(25024);
  const auto all = Captured();
  ASSERT_EQ(all.size(), 2u);
  EXPECT_EQ(Samples(all[0].tick), 24000 + 23850);
  EXPECT_EQ(all[0].pass, 0);
  EXPECT_EQ(Samples(all[1].tick), 24000 + 490);
  EXPECT_EQ(all[1].pass, 1);
}

TEST_F(CaptureTest, AKeyJustBeforeItBeginsIsAtItsStartAndTheRestOfTheCountIsNot) {
  rack.PlaySong(static_cast<double>(kBeat), true);
  const std::int64_t begins = 4 * kBeatSamples;
  PlayTo(begins - 24000);
  Strike(begins - 23990);
  PlayTo(begins - 2048);
  Strike(begins - 2040);
  PlayTo(begins + 1024);
  Strike(begins + 1030, false);
  PlayTo(begins + 1088);
  const auto all = Captured();
  ASSERT_EQ(all.size(), 2u);
  EXPECT_EQ(all[0].tick, kBeat);
  EXPECT_EQ(Samples(all[1].tick), 24000 + 1030);
}

TEST_F(CaptureTest, AnotherTempoOrOutputKeepsThePlace) {
  rack.PlaySong(0);
  PlayTo(6336);  // A block more has been asked for: 6400.
  rack.SetTimeline({.tempo = {{0, 240}}});
  PlayTo(12800);
  Strike(12810);
  PlayTo(12864);
  rack.Prepare(kRate, kBlock);
  PlayTo(12928);
  Strike(12930);
  PlayTo(12992);
  const auto all = Captured();
  ASSERT_EQ(all.size(), 2u);
  EXPECT_EQ(Samples(all[0].tick), 6400 + 2 * 6410);
  EXPECT_EQ(Samples(all[1].tick), 6400 + 2 * 6530);
}

TEST_F(CaptureTest, AnotherOutputAsItCountsInLosesNothing) {
  rack.PlaySong(0, true);
  PlayTo(kBeatSamples);
  rack.Prepare(kRate, kBlock);
  PlayTo(4 * kBeatSamples + 640);
  Strike(4 * kBeatSamples + 650);
  PlayTo(4 * kBeatSamples + 704);
  const auto all = Captured();
  ASSERT_EQ(all.size(), 1u);
  EXPECT_EQ(Samples(all[0].tick), 650);
}

TEST_F(CaptureTest, WhatWasHeardBeforeTheSongWentElsewhereSaysSo) {
  rack.Prepare(kRate, kBlock, 480);
  rack.PlaySong(0);
  PlayTo(6400);
  const int told = board.told;
  rack.PlaySong(static_cast<double>(8 * kBeat));
  PlayTo(6464);
  Strike(6470);  // While it plays from there, but isn't heard to.
  PlayTo(6528);
  const auto all = Captured();
  ASSERT_EQ(all.size(), 1u);
  EXPECT_EQ(Samples(all[0].tick), 6470 - 480);
  EXPECT_EQ(all[0].told, told);
  EXPECT_NE(board.told, told);
}

TEST_F(CaptureTest, AnotherRateKeepsThePlace) {
  rack.PlaySong(0);
  PlayTo(6336);
  rack.Prepare(2 * kRate, kBlock);
  std::array<float, kBlock> side;
  const std::array out{side.data(), side.data()};
  for (int i = 0; i < 10; ++i) rack.Play(out.data(), 2, kBlock, 1.0 + i * 64 / 96000.0);
  rack.Send(1, juce::MidiMessage::noteOn(1, 60, 0.8f).withTimeStamp(1.0 + 9 * 64 / 96000.0));
  rack.Play(out.data(), 2, kBlock, 1.0 + 10 * 64 / 96000.0);
  const auto all = Captured();
  ASSERT_EQ(all.size(), 1u);
  EXPECT_EQ(Samples(all[0].tick), 6400 + 9 * 32);
}

// A tenth of a second.
TEST_F(CaptureTest, AKeyIsMeantForTheStartIfItIsLittleBeforeIt) {
  rack.PlaySong(static_cast<double>(kBeat), true);
  const std::int64_t begins = 4 * kBeatSamples;
  PlayTo(begins - 4900);
  Strike(begins - 4850);
  PlayTo(begins - 4800);
  Strike(begins - 4750);
  PlayTo(begins);
  EXPECT_EQ(Captured().size(), 1u);
}

// 200 ms, as a wireless speaker might have.
TEST_F(CaptureTest, KeysHeardBeforeANewTempoKeepTheirPlace) {
  constexpr int kDelay = 9600;
  rack.Prepare(kRate, kBlock, kDelay);
  rack.PlaySong(0);
  PlayTo(96000);
  rack.SetTimeline({.tempo = {{0, 240}}});
  Strike(96010);
  PlayTo(96064 + kDelay + 960);
  Strike(96064 + kDelay + 1000);
  PlayTo(96064 + kDelay + 1024);
  const auto all = Captured();
  ASSERT_EQ(all.size(), 2u);
  EXPECT_EQ(Samples(all[0].tick), 96010 - kDelay);
  EXPECT_EQ(Samples(all[1].tick), 96064 + 2 * 1000);
}

TEST_F(CaptureTest, AKeyPressedAsTheSoundStallsIsNoFurtherThanTheSong) {
  rack.SetTimeline({.loop = Loop{0, kBeat}});
  rack.PlaySong(0);
  PlayTo(kBeatSamples - 640);
  Strike(kBeatSamples + 5000);
  Stall(10000);
  PlayTo(kBeatSamples + 10000);
  const auto all = Captured();
  ASSERT_EQ(all.size(), 1u);
  EXPECT_EQ(all[0].pass, 0);
  EXPECT_LE(all[0].tick, kBeat);
}

TEST_F(CaptureTest, AnEarlyKeyIsExactlyAtTheStart) {
  rack.SetTimeline({.tempo = {{0, 62}}});
  rack.PlaySong(static_cast<double>(17 * kBeat), true);
  const auto begins = std::llround(4 * 60.0 / 62 * kRate);
  PlayTo(begins - 2400);
  Strike(begins - 2390);
  PlayTo(begins - 2300);
  const auto all = Captured();
  ASSERT_EQ(all.size(), 1u);
  EXPECT_EQ(all[0].tick, static_cast<double>(17 * kBeat));
}

TEST_F(CaptureTest, SaysHowOftenItWentRoundOnceItHasStopped) {
  rack.SetTimeline({.loop = Loop{0, kBeat}});
  rack.PlaySong(0);
  PlayTo(2 * kBeatSamples + 640);
  EXPECT_EQ(board.pass, 2);
  rack.StopSong();
  PlayTo(2 * kBeatSamples + 704);
  EXPECT_EQ(board.pass, 2);
  rack.PlaySong(0);
  PlayTo(2 * kBeatSamples + 768);
  EXPECT_EQ(board.pass, 0);
}

TEST_F(CaptureTest, NothingAllocatesAsItCountsInAndTakesDownWhatIsPlayed) {
  rack.PlaySong(0, true);
  for (int i = 0; i < 100; ++i) Strike(4 * kBeatSamples);
  std::array<float, kBlock> side;
  const std::array out{side.data(), side.data()};
  int at = 0;
  const auto play = [&](int samples) {
    for (const int end = at + samples; at < end; at += kBlock)
      rack.Play(out.data(), 2, kBlock, at * kSample);
  };
  EXPECT_EQ(audio::testing::AllocationsIn([&] { play(4 * kBeatSamples + 640); }), 0);
  for (int i = 0; i < 100; ++i) Strike(at - 10);
  EXPECT_EQ(audio::testing::AllocationsIn([&] { play(kBlock); }), 0);
  EXPECT_GE(Captured().size(), 100u);
}

TEST_F(CaptureTest, OnesThatNobodyTakesAreLostAndHoldNothingUp) {
  rack.PlaySong(0);
  PlayTo(640);
  for (int i = 0; i < 3 * static_cast<int>(Captures::kMost); ++i) {
    Strike(640);
    if (i % 100 == 0) PlayTo(1280 + i * 64);
  }
  EXPECT_EQ(Captured().size(), static_cast<size_t>(Captures::kMost));
  EXPECT_TRUE(Captured().empty());
}

}  // namespace
}  // namespace engine
