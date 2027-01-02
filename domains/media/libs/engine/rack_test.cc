#include "domains/media/libs/engine/rack.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <functional>
#include <limits>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "domains/media/libs/audio/testing/allocations.h"
#include "domains/media/libs/engine/nonblocking.h"
#include "domains/media/libs/engine/testing/instrument.h"

namespace engine {
namespace {

constexpr int kBlock = 64;
constexpr double kHalf = -6.020599913279624;  // Decibels.

// Holds a level for as long as it has a note.
class Tone : public testing::Instrument {
 public:
  explicit Tone(float level, int channels = 2) : Instrument(channels), level_(level) {}

  std::function<void()> on_block = [] {};
  std::vector<int> blocks;
  std::vector<int> positions;  // Of its events, in the block they came in.
  std::string heard;           // Since it was last cleared, if it is to keep it.
  bool keeps = false;
  double rate = 0;
  int block = 0, events = 0;

  void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override {
    const MayBlock may_block;  // For what the test writes down.
    on_block();
    if (blocks.size() < blocks.capacity()) blocks.push_back(audio.getNumSamples());
    for (const auto event : midi) {
      held_ = event.getMessage().isNoteOn();
      ++events;
      if (positions.size() < positions.capacity()) positions.push_back(event.samplePosition);
      if (keeps) heard += event.getMessage().getDescription().toStdString() + "\n";
    }
    // On top of what is there, as an effect would.
    for (int c = 0; held_ && c < audio.getNumChannels(); ++c)
      juce::FloatVectorOperations::add(audio.getWritePointer(c), level_, audio.getNumSamples());
  }
  void prepareToPlay(double to, int most) override {
    rate = to;
    block = most;
  }

 private:
  const float level_;
  bool held_ = false;
};

class RackTest : public ::testing::Test {
 protected:
  RackTest() { rack.Prepare(48000, kBlock); }

  static juce::MidiMessage Note(double at = 0.0) {
    return juce::MidiMessage::noteOn(1, 60, juce::uint8{100}).withTimeStamp(at);
  }
  static std::string Said(const juce::MidiMessage& message) {
    return message.getDescription().toStdString() + "\n";
  }
  void Press(int track) { rack.Send(track, Note()); }
  // The last sample on each side. What was there before must not matter.
  std::array<float, 2> Hear(int samples = kBlock, double now = 0.0) {
    std::array<std::vector<float>, 2> audio;
    for (auto& side : audio) side.assign(static_cast<size_t>(samples), 9.0f);
    const std::array out{audio[0].data(), audio[1].data()};
    rack.Play(out.data(), 2, samples, now);
    return {audio[0].back(), audio[1].back()};
  }
  using Sides = std::array<float, 2>;

  Board board{};
  Rack rack{board};
};

TEST_F(RackTest, IsSilentWithNothingInIt) { EXPECT_EQ(Hear(), (Sides{0.0f, 0.0f})); }

TEST_F(RackTest, MixesTracksAndSendsEachItsOwnNotes) {
  Tone one(0.25f), two(0.5f);
  rack.Add(1, one);
  rack.Add(2, two);
  Press(1);
  EXPECT_EQ(Hear(), (Sides{0.25f, 0.25f}));
  Press(2);
  EXPECT_EQ(Hear(), (Sides{0.75f, 0.75f}));
  rack.Send(1, juce::MidiMessage::noteOff(1, 60));
  EXPECT_EQ(Hear(), (Sides{0.5f, 0.5f}));
  rack.Remove(2);
  EXPECT_EQ(Hear(), (Sides{0.0f, 0.0f}));
}

TEST_F(RackTest, ANoteForNobodyIsLost) {
  Press(1);
  Hear();
  Tone one(0.25f);
  rack.Add(1, one);
  EXPECT_EQ(Hear(), (Sides{0.0f, 0.0f}));
}

TEST_F(RackTest, PlaysMonoOnBothSidesAndTheFirstPairOfMany) {
  Tone mono(0.25f, 1), many(0.5f, 6);
  rack.Add(1, mono);
  rack.Add(2, many);
  Press(1);
  EXPECT_EQ(Hear(), (Sides{0.25f, 0.25f}));
  Press(2);
  EXPECT_EQ(Hear(), (Sides{0.75f, 0.75f}));
}

TEST_F(RackTest, TakesABlockLongerThanItWasTold) {
  Tone tone(0.25f);
  tone.blocks.reserve(8);
  rack.Add(1, tone);
  Press(1);
  EXPECT_EQ(Hear(2 * kBlock + 1), (Sides{0.25f, 0.25f}));
  EXPECT_EQ(tone.blocks, (std::vector{kBlock, kBlock, 1}));
  EXPECT_EQ(tone.events, 1);  // Not once for each.
}

TEST_F(RackTest, PreparesItsPluginsAgainForANewRate) {
  Tone tone(0.25f);
  rack.Add(1, tone);
  rack.Prepare(96000, 2 * kBlock);
  EXPECT_EQ(tone.rate, 96000);
  EXPECT_EQ(tone.block, 2 * kBlock);
  Press(1);
  EXPECT_EQ(Hear(2 * kBlock), (Sides{0.25f, 0.25f}));
}

// As far into the next block as they came into the last.
TEST_F(RackTest, EventsLandOnTheirSample) {
  constexpr double kSample = 1.0 / 48000, kStart = 100.0;
  Tone tone(0.25f);
  tone.positions.reserve(8);
  rack.Add(1, tone);
  Hear(kBlock, kStart);
  for (const double at : {0.5, 10.5, 40.5}) rack.Send(1, Note(kStart + at * kSample));
  Hear(kBlock, kStart + kBlock * kSample);
  EXPECT_EQ(tone.positions, (std::vector{0, 10, 40}));
}

TEST_F(RackTest, EventsFromOutsideTheLastBlockLandAtItsNearestEndInOrder) {
  constexpr double kStart = 100.0;
  Tone tone(0.25f);
  tone.positions.reserve(8);
  rack.Add(1, tone);
  rack.Send(1, Note(kStart));  // Before there was one.
  Hear(kBlock, kStart);
  for (const double at : {-5.0, 5.0, 0.0}) rack.Send(1, Note(kStart + at));
  Hear(kBlock, kStart + 1.0);
  EXPECT_EQ(tone.positions, (std::vector{0, 0, kBlock - 1, kBlock - 1}));
}

TEST_F(RackTest, EventsLandOnTheirSampleInABlockLongerThanItWasTold) {
  constexpr double kSample = 1.0 / 48000, kStart = 100.0;
  Tone tone(0.25f);
  tone.positions.reserve(8);
  rack.Add(1, tone);
  Hear(3 * kBlock, kStart);
  for (const double at : {3.5, kBlock + 5.5, 2 * kBlock + 7.5})
    rack.Send(1, Note(kStart + at * kSample));
  Hear(3 * kBlock, kStart + 3 * kBlock * kSample);
  EXPECT_EQ(tone.positions, (std::vector{3, 5, 7}));
}

// The last block may have been long ago.
TEST_F(RackTest, WhatComesBeforeTheFirstBlockLandsAtItsStart) {
  constexpr double kStart = 100.0;
  Tone tone(0.25f);
  rack.Add(1, tone);
  Hear(kBlock, kStart);
  rack.Prepare(48000, kBlock);
  Hear(kBlock, kStart);  // Takes what puts it to rest.
  rack.Prepare(48000, kBlock);
  tone.positions.reserve(8);
  rack.Send(1, Note(kStart + 5.0));
  Hear(kBlock, kStart + 5.1);
  EXPECT_EQ(tone.positions, (std::vector{0, 0, 0, 0, 0, 0}));
}

// Nothing took them, so a key's release may be lost.
TEST_F(RackTest, StartsFromRestWithoutWhatCameWhileNothingPlayed) {
  Tone tone(0.25f);
  tone.keeps = true;
  rack.Add(1, tone);
  Press(1);
  Hear();
  for (int i = 0; i < 5000; ++i) Press(1);
  rack.Prepare(48000, kBlock);
  tone.heard.clear();
  EXPECT_EQ(Hear(), (Sides{0.0f, 0.0f}));
  EXPECT_EQ(tone.heard, Said(juce::MidiMessage::allNotesOff(1)) +
                            Said(juce::MidiMessage::controllerEvent(1, 64, 0)) +
                            Said(juce::MidiMessage::controllerEvent(1, 1, 0)) +
                            Said(juce::MidiMessage::pitchWheel(1, 8192)) +
                            Said(juce::MidiMessage::allControllersOff(1)));
  Press(1);
  EXPECT_EQ(Hear(), (Sides{0.25f, 0.25f}));
}

TEST_F(RackTest, SaysWhichIsRunningAndHowLoudItGot) {
  Tone one(0.25f), two(0.5f);
  std::vector<int> ran;
  one.on_block = two.on_block = [&] { ran.push_back(board.audio.plugin); };
  rack.Add(1, one);
  rack.Add(2, two);
  const unsigned before = board.audio.turns;
  Press(2);
  Hear();
  EXPECT_EQ(ran, (std::vector{1, 2}));
  EXPECT_EQ(board.audio.turns, before + 2);
  EXPECT_EQ(board.audio.plugin, 0);
  rack.Send(2, juce::MidiMessage::noteOff(1, 60));
  Hear();
  EXPECT_EQ(board.peak, 0.5f);
}

TEST_F(RackTest, ItIsAsLoudBelowZero) {
  Tone tone(-0.5f);
  rack.Add(1, tone);
  Press(1);
  Hear();
  EXPECT_EQ(board.peak, 0.5f);
}

TEST_F(RackTest, DropsNotesRatherThanWaitWhenThereAreTooMany) {
  Tone tone(0.25f);
  rack.Add(1, tone);
  for (int i = 0; i < 5000; ++i) Press(1);
  EXPECT_EQ(Hear(), (Sides{0.25f, 0.25f}));
  EXPECT_GT(tone.events, 1000);  // All that fit, at once.
}

TEST_F(RackTest, ManyThreadsCanSend) {
  Tone tone(0.25f);
  rack.Add(1, tone);
  for (int round = 1; round <= 100; ++round) {
    std::atomic<int> ready = 0;
    const auto send = [&] {
      ++ready;
      while (ready < 2) {
      }
      for (int i = 0; i < 400; ++i) Press(1);
    };
    std::thread a(send), b(send);
    a.join();
    b.join();
    Hear();
    ASSERT_EQ(tone.events, 800 * round);
  }
}

TEST_F(RackTest, IgnoresAMessageThatIsTooLong) {
  Tone tone(0.25f);
  rack.Add(1, tone);
  const std::vector<juce::uint8> many(1000, 1);
  rack.Send(1, juce::MidiMessage::createSysExMessage(many.data(), static_cast<int>(many.size())));
  Press(1);
  EXPECT_EQ(Hear(), (Sides{0.25f, 0.25f}));
  EXPECT_EQ(tone.events, 1);
}

TEST_F(RackTest, ATapHasWhatItsTrackAddsToTheMix) {
  Tone one(0.25f), two(0.5f, 1);
  rack.SetMix(2, {.volume = kHalf});
  rack.Add(1, one);
  rack.Add(2, two);
  Press(1);
  Press(2);
  constexpr int kLong = 3 * kBlock + 5;
  std::vector<std::vector<float>> audio(8, std::vector<float>(kLong, 9.0f));
  const auto sides = [&](size_t i) {
    return std::array{audio[2 * i].data(), audio[2 * i + 1].data()};
  };
  const auto mix = sides(0), first = sides(1), second = sides(2), nobody = sides(3);
  const std::array taps{Rack::Tap{2, second.data()}, Rack::Tap{1, first.data()},
                        Rack::Tap{3, nobody.data()}};
  rack.Play(mix.data(), 2, kLong, 0.0, taps);
  const std::array levels{0.5f, 0.25f, 0.25f, 0.0f};
  for (size_t i = 0; i < audio.size(); ++i)
    EXPECT_EQ(audio[i], std::vector<float>(kLong, levels[i / 2])) << i;
  EXPECT_EQ(one.events, 1);
}

TEST_F(RackTest, PlaysToAnyNumberOfOutputs) {
  Tone tone(0.25f);
  rack.Add(1, tone);
  Press(1);
  for (const int channels : {1, 2, 4}) {
    std::vector<std::vector<float>> audio(4, std::vector<float>(kBlock, 9.0f));
    std::vector<float*> out;
    for (int c = 0; c < channels; ++c) out.push_back(audio[static_cast<size_t>(c)].data());
    rack.Play(out.data(), channels, kBlock, 0.0);
    for (int c = 0; c < 4; ++c)
      EXPECT_EQ(audio[static_cast<size_t>(c)].back(), c >= channels ? 9.0f : c < 2 ? 0.25f : 0.0f);
  }
}

TEST_F(RackTest, NothingAllocatesWhilePlayingEvenWhenItIsFull) {
  Tone one(0.25f), many(0.5f, 6);
  rack.Add(1, one);
  rack.Add(2, many);
  rack.SetMix(2, {.volume = kHalf, .pan = 0.5});  // It is on its way there.
  for (int i = 0; i < 5000; ++i) Press(2);
  std::array<std::array<float, kBlock>, 4> audio;
  const std::array out{audio[0].data(), audio[1].data()};
  const std::array own{audio[2].data(), audio[3].data()};
  const std::array taps{Rack::Tap{2, own.data()}};
  EXPECT_EQ(audio::testing::AllocationsIn([&] { rack.Play(out.data(), 2, kBlock, 0.0, taps); }), 0);
}

// For the thread sanitizer.
TEST_F(RackTest, NothingPlaysOneThatWasRemovedWhileItPlayed) {
  std::atomic<bool> done = false, entered = false;
  std::thread audio([&] {
    while (!done) Hear();
  });
  for (int i = 0; i < 200; ++i) {
    std::atomic<bool> removed = false, late = false;
    entered = false;
    Tone tone(0.25f);
    tone.on_block = [&] {
      entered = true;
      std::this_thread::yield();
      if (removed) late = true;
    };
    rack.Add(1, tone);
    Press(1);
    while (!entered) std::this_thread::yield();
    rack.SetMix(1, {.volume = -0.1 * i});
    rack.Remove(1);
    removed = true;
    std::this_thread::yield();
    EXPECT_FALSE(late);
  }
  done = true;
  audio.join();
}

TEST_F(RackTest, EachTrackHasItsOwnVolumeAndPan) {
  Tone one(0.25f), mono(0.5f, 1);
  rack.SetMix(1, {.volume = kHalf});  // From its first sample, if it is told first.
  rack.Add(1, one);
  rack.Add(2, mono);
  const auto expect = [&](float left, float right) {
    for (int i = 0; i < 20; ++i) Hear();
    const auto heard = Hear();
    EXPECT_FLOAT_EQ(heard[0], left);
    EXPECT_FLOAT_EQ(heard[1], right);
  };
  Press(1);
  EXPECT_FLOAT_EQ(Hear()[0], 0.125f);
  expect(0.125f, 0.125f);
  Press(2);
  rack.SetMix(2, {.pan = 0.75});
  expect(0.25f, 0.625f);
  rack.SetMix(2, {.pan = -1.0});
  expect(0.625f, 0.125f);
  rack.SetMix(2, {.volume = Mix::kQuietest});  // Which is silence, however far up the rest is.
  expect(0.125f, 0.125f);
  rack.SetMix(1, {.volume = Mix::kLoudest});
  expect(0.49881557f, 0.49881557f);
  rack.SetMix(1, {.volume = Mix::kLoudest, .mute = true});
  expect(0.0f, 0.0f);
  rack.Remove(1);  // Its number is free, and so is how it was mixed.
  rack.Add(1, one);
  expect(0.25f, 0.25f);
}

TEST_F(RackTest, AMutedTrackPlaysOnUnheard) {
  Tone tone(0.25f);
  rack.Add(1, tone);
  rack.SetMix(1, {.mute = true});
  Press(1);
  for (int i = 0; i < 20; ++i) Hear();
  EXPECT_EQ(Hear(), (Sides{0.0f, 0.0f}));
  rack.SetMix(1, {});
  for (int i = 0; i < 20; ++i) Hear();
  EXPECT_EQ(Hear(), (Sides{0.25f, 0.25f}));
}

TEST_F(RackTest, EachTracksMeterShowsWhatItAddsToTheMix) {
  Tone one(0.25f), two(-0.5f);
  rack.SetMix(2, {.volume = kHalf, .pan = 0.5});
  rack.Add(1, one);
  rack.Add(2, two);
  Press(1);
  Press(2);
  Hear();
  EXPECT_FLOAT_EQ(board.PeakOf(1), 0.25f);
  EXPECT_FLOAT_EQ(board.PeakOf(2), 0.25f);
  rack.SetMix(2, {.mute = true});
  for (int i = 0; i < 20; ++i) Hear();
  EXPECT_FLOAT_EQ(board.PeakOf(2).exchange(0.0f), 0.25f);  // It is the loudest until it is taken.
  Hear();
  EXPECT_EQ(board.PeakOf(2), 0.0f);
  rack.SetMix(1, {.pan = -0.5});  // The louder side, whichever it is.
  for (int i = 0; i < 20; ++i) Hear();
  board.PeakOf(1) = 0.0f;
  Hear();
  EXPECT_FLOAT_EQ(board.PeakOf(1), 0.25f);
}

TEST_F(RackTest, APluginThatGoesWrongCanBeMuted) {
  Tone good(0.25f), bad(std::numeric_limits<float>::infinity());
  rack.SetMix(2, {.mute = true});
  rack.Add(1, good);
  rack.Add(2, bad);
  Press(1);
  Press(2);
  EXPECT_EQ(Hear(), (Sides{0.25f, 0.25f}));
}

TEST_F(RackTest, PanLosesNothingOnOneOutput) {
  for (const double pan : {-1.0, 0.0, 1.0}) {
    Tone tone(0.25f);
    rack.SetMix(1, {.pan = pan});
    rack.Add(1, tone);
    Press(1);
    std::array<float, kBlock> only;
    const std::array out{only.data()};
    for (int i = 0; i < 20; ++i) rack.Play(out.data(), 1, kBlock, 0.0);
    EXPECT_EQ(only.back(), 0.25f) << pan;
    rack.Remove(1);
  }
}

TEST_F(RackTest, NothingClicksAsTheMixChanges) {
  Tone tone(0.25f);
  rack.Add(1, tone);
  Press(1);
  std::vector<float> left, right;
  const auto play = [&] {
    std::array<float, kBlock> sides[2];
    const std::array out{sides[0].data(), sides[1].data()};
    for (int i = 0; i < 20; ++i) {
      rack.Play(out.data(), 2, kBlock, 0.0);
      left.insert(left.end(), sides[0].begin(), sides[0].end());
      right.insert(right.end(), sides[1].begin(), sides[1].end());
    }
  };
  play();
  for (const Mix& mix : {Mix{.volume = 6.0}, Mix{.volume = 6.0, .pan = -1.0}, Mix{.pan = 1.0},
                         Mix{.volume = -40.0}, Mix{}, Mix{.mute = true}, Mix{.volume = 6.0}}) {
    rack.SetMix(1, mix);
    play();
  }
  for (const auto& side : {left, right}) {
    float jump = 0.0f;
    for (size_t i = 1; i < side.size(); ++i) jump = std::max(jump, std::abs(side[i] - side[i - 1]));
    EXPECT_GT(jump, 0.0f);
    EXPECT_LT(jump, 0.25f / 100);
  }
}

// A jump in the sound is heard as a click.
TEST_F(RackTest, NothingClicksAsTracksComeAndGoAndTheSongStartsAndStops) {
  Tone held(0.25f), other(0.5f);
  rack.Prepare(48000, 48000);    // Or Remove gives up on a machine that is slow.
  rack.SetMix(1, {.pan = 1.0});  // As the left is at rest by then, only the right can click.
  rack.Add(1, held);
  Press(1);
  Hear();
  std::atomic<bool> done = false;
  std::vector<float> sound;
  sound.reserve(48000 * 20);
  std::thread audio([&] {
    std::array<float, kBlock> left, right;
    const std::array out{left.data(), right.data()};
    while (!done) {
      rack.Play(out.data(), 2, kBlock, 0.0);
      if (sound.size() + kBlock <= sound.capacity())
        sound.insert(sound.end(), right.begin(), right.end());
      std::this_thread::sleep_for(std::chrono::microseconds(100));
    }
  });
  const auto wait = [] { std::this_thread::sleep_for(std::chrono::milliseconds(20)); };
  wait();
  rack.Add(2, other);
  wait();
  rack.PlaySong(0);
  wait();
  rack.StopSong();
  wait();
  const auto start = std::chrono::steady_clock::now();
  rack.Remove(1);                                                                // As it sounds.
  EXPECT_LT(std::chrono::steady_clock::now() - start, std::chrono::seconds(2));  // Not all it may.
  wait();
  done = true;
  audio.join();
  EXPECT_EQ(sound.front(), 0.25f);
  EXPECT_EQ(sound.back(), 0.0f);
  float jump = 0.0f;
  for (size_t i = 1; i < sound.size(); ++i)
    jump = std::max(jump, std::abs(sound[i] - sound[i - 1]));
  EXPECT_LT(jump, 0.25f / 100);
  const auto fading =
      std::ranges::count_if(sound, [](float each) { return each > 0.0f && each < 0.25f; });
  EXPECT_NEAR(fading, 480, kBlock);
}

// As when a song with many tracks is closed.
TEST_F(RackTest, RemovingManyWaitsOnceAtMostForAnOutputThatHasStopped) {
  std::vector<std::unique_ptr<Tone>> tones;
  for (int i = 0; i < 40; ++i) rack.Add(i, *tones.emplace_back(std::make_unique<Tone>(0.01f)));
  const auto remove = [&](int from, int to) {
    const auto start = std::chrono::steady_clock::now();
    for (int i = from; i < to; ++i) rack.Remove(i);
    return std::chrono::steady_clock::now() - start;
  };
  EXPECT_LT(remove(0, 20), std::chrono::milliseconds(60));  // Less than one wait.
  Hear();
  EXPECT_LT(remove(20, 40), std::chrono::milliseconds(600));  // And than half of 20.
}

}  // namespace
}  // namespace engine
