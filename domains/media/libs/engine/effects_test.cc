// What a rack does with effects.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <functional>
#include <limits>
#include <memory>
#include <thread>
#include <vector>

#include "domains/media/libs/audio/testing/allocations.h"
#include "domains/media/libs/engine/rack.h"
#include "domains/media/libs/engine/testing/instrument.h"

namespace engine {
namespace {

constexpr int kBlock = 64;
constexpr double kHalf = -6.020599913279624;  // Decibels.

using Sides = std::array<float, 2>;

// Holds a level for as long as it has a note. The right has half of it.
class Tone final : public testing::Instrument {
 public:
  explicit Tone(float level, int latency = 0, int channels = 2)
      : Instrument(channels), level_(level) {
    setLatencySamples(latency);
  }
  void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override {
    for (const auto event : midi) held_ = event.getMessage().isNoteOn();
    for (int c = 0; c < audio.getNumChannels(); ++c)
      juce::FloatVectorOperations::fill(audio.getWritePointer(c),
                                        held_ ? level_ / static_cast<float>(c + 1) : 0.0f,
                                        audio.getNumSamples());
  }

 private:
  const float level_;
  bool held_ = false;
};

// A low tone, so that a jump in time is one in the sound too.
class Hum final : public testing::Instrument {
 public:
  void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer&) override {
    for (int i = 0; i < audio.getNumSamples(); ++i, ++at_)
      for (int c = 0; c < 2; ++c)
        audio.setSample(c, i, 0.25f * static_cast<float>(std::sin(at_ * 0.006)));
  }

 private:
  int at_ = 0;
};

// Clicks once for each note, and is late by as much as it says.
class Click final : public testing::Instrument {
 public:
  void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override {
    for (const auto event : midi)
      if (event.getMessage().isNoteOn())
        for (int c = 0; c < 2; ++c) audio.setSample(c, event.samplePosition, 0.5f);
  }
};

// Multiplies by one number and adds another, late.
class Effect final : public testing::Instrument {
 public:
  explicit Effect(float times, float plus = 0.0f, int late = 0, int in = 2, int out = 2)
      : Instrument(in, out), times_(times), plus_(plus) {
    BeLate(late);
  }
  void BeLate(int samples) {
    late_ = samples;
    setLatencySamples(samples);
  }
  void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override {
    events += midi.getNumEvents();
    ++blocks;
    const auto size = kept_[0].size();
    for (int i = 0; i < audio.getNumSamples(); ++i, ++at_)
      for (int c = 0; c < audio.getNumChannels(); ++c) {
        auto& kept = kept_[static_cast<size_t>(std::min(c, 1))];
        kept[at_ % size] = audio.getSample(c, i);
        audio.setSample(c, i,
                        kept[(at_ + size - static_cast<size_t>(late_)) % size] * times_ + plus_);
      }
  }
  void reset() override {
    for (auto& kept : kept_) std::ranges::fill(kept, 0.0f);
    ++resets;
  }
  int events = 0, blocks = 0, resets = 0;

 private:
  const float times_, plus_;
  std::atomic<int> late_ = 0;
  std::array<std::array<float, 4096>, 2> kept_{};
  size_t at_ = 0;
};

class EffectsTest : public ::testing::Test {
 protected:
  EffectsTest() { rack.Prepare(48000, kBlock); }

  void Press(int track) { rack.Send(track, juce::MidiMessage::noteOn(1, 60, juce::uint8{100})); }
  void LetGo(int track) { rack.Send(track, juce::MidiMessage::noteOff(1, 60)); }
  // Plays on, and keeps what it hears.
  void Hear(int blocks = 1, std::span<const Rack::Tap> taps = {}) {
    for (int i = 0; i < blocks; ++i) {
      std::array<std::array<float, kBlock>, 2> audio;
      const std::array out{audio[0].data(), audio[1].data()};
      rack.Play(out.data(), 2, kBlock, 0.0, taps);
      for (size_t c = 0; c < 2; ++c)
        heard[c].insert(heard[c].end(), audio[c].begin(), audio[c].end());
    }
  }
  // Once any change is over.
  Sides Settles() {
    Hear(100);
    return {heard[0].back(), heard[1].back()};
  }
  // The greatest difference between neighbours.
  float Jump() const {
    float jump = 0.0f;
    for (const auto& side : heard)
      for (size_t i = 1; i < side.size(); ++i)
        jump = std::max(jump, std::abs(side[i] - side[i - 1]));
    return jump;
  }
  // Where each click began on the left.
  std::vector<int> Clicks() const {
    std::vector<int> at;
    for (size_t i = 0; i < heard[0].size(); ++i)
      if (heard[0][i] != 0.0f) at.push_back(static_cast<int>(i));
    return at;
  }
  // Plays on another thread while `change` runs, as that may wait for it.
  void While(const std::function<void()>& change) {
    std::atomic<bool> done = false;
    std::thread audio([&] {
      while (!done) {
        Hear();
        std::this_thread::sleep_for(std::chrono::microseconds(100));
      }
      Hear(100);
    });
    change();
    done = true;
    audio.join();
  }

  std::array<std::vector<float>, 2> heard;
  Board board{};
  Rack rack{board};
};

TEST_F(EffectsTest, EachTrackAndThenTheMixGoThroughTheirsInOrder) {
  Tone one(0.25f), two(0.5f);
  Effect twice(2.0f), plus(1.0f, 0.125f), half(0.5f);
  rack.SetChains({{1, {{{10}, {11}}}}, {kMix, {{{12}}}}});
  rack.Add(1, one);
  rack.Add(2, two);
  rack.Add(10, twice);
  rack.Add(11, plus);
  rack.Add(12, half);
  Press(1);
  Press(2);
  EXPECT_EQ(Settles(), (Sides{(0.625f + 0.5f) / 2, (0.375f + 0.25f) / 2}));
  While([&] { rack.SetChains({{1, {{{11}, {10}}}}, {kMix, {{{12}}}}}); });
  EXPECT_EQ(Settles(), (Sides{(0.75f + 0.5f) / 2, (0.5f + 0.25f) / 2}));
  EXPECT_EQ(twice.events + plus.events + half.events, 0);
}

TEST_F(EffectsTest, VolumeComesAfterThemAndSoDoTheMeterAndTheTap) {
  Tone tone(0.25f);
  Effect plus(1.0f, 0.25f), mix(2.0f);
  rack.SetChains({{1, {{{10}}}}, {kMix, {{{11}}}}});
  rack.SetMix(1, {.volume = kHalf});
  rack.Add(1, tone);
  rack.Add(10, plus);
  rack.Add(11, mix);
  Press(1);
  std::array<std::array<float, kBlock>, 2> own;
  const std::array out{own[0].data(), own[1].data()};
  const std::array taps{Rack::Tap{1, out.data()}};
  Hear(100, taps);
  board.PeakOf(1) = 0.0f;
  Hear(1, taps);
  EXPECT_NEAR(own[0].back(), 0.25f, 1e-6f);  // Before what the mix goes through.
  EXPECT_NEAR(heard[0].back(), 0.5f, 1e-6f);
  EXPECT_NEAR(board.PeakOf(1), 0.25f, 1e-6f);
}

// They may load in any order, or never.
TEST_F(EffectsTest, OneThatIsNotThereIsPassedByAndOneInNoChainIsNotHeard) {
  Tone tone(0.25f);
  Effect plus(1.0f, 0.25f);
  rack.SetChains({{1, {{{10}, {11}}}}});
  rack.Add(1, tone);
  Press(1);
  EXPECT_EQ(Settles(), (Sides{0.25f, 0.125f}));
  rack.Add(11, plus);
  EXPECT_EQ(Settles(), (Sides{0.5f, 0.375f}));
  While([&] { rack.SetChains({}); });
  EXPECT_EQ(Settles(), (Sides{0.25f, 0.125f}));
}

TEST_F(EffectsTest, MonoAndStereoGoThroughEachOther) {
  Tone stereo(0.5f), mono(0.5f, 0, 1);
  Effect to_mono(1.0f, 0.0f, 0, 1, 1), to_stereo(2.0f);
  rack.SetChains({{1, {{{10}}}}, {2, {{{11}}}}});
  rack.Add(1, stereo);
  rack.Add(2, mono);
  rack.Add(10, to_mono);
  rack.Add(11, to_stereo);
  Press(1);
  EXPECT_EQ(Settles(), (Sides{0.375f, 0.375f}));  // Half of both sides.
  LetGo(1);
  Press(2);
  EXPECT_EQ(Settles(), (Sides{1.0f, 1.0f}));
}

TEST_F(EffectsTest, AMixOnOneOutputGoesThroughItsEffectsToo) {
  Tone tone(0.25f);
  Effect twice(2.0f);
  rack.SetChains({{kMix, {{{10}}}}});
  rack.Add(1, tone);
  rack.Add(10, twice);
  Press(1);
  std::array<float, kBlock> only;
  const std::array out{only.data()};
  for (int i = 0; i < 100; ++i) rack.Play(out.data(), 1, kBlock, 0.0);
  EXPECT_EQ(only.back(), 0.5f);
}

TEST_F(EffectsTest, AMixOnOneOutputHasBothSidesOfThem) {
  struct : testing::Instrument {
    using Instrument::Instrument;
    void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer&) override {
      audio.clear(1, 0, audio.getNumSamples());
    }
  } left_only{2, 2};
  Tone tone(0.25f);
  rack.SetChains({{kMix, {{{10}}}}});
  rack.Add(1, tone);
  rack.Add(10, left_only);
  Press(1);
  std::array<float, kBlock> only;
  const std::array out{only.data()};
  for (int i = 0; i < 100; ++i) rack.Play(out.data(), 1, kBlock, 0.0);
  EXPECT_EQ(only.back(), 0.125f);
}

// As at a loop's end, and with a longer block than it was told.
TEST_F(EffectsTest, WorkOnAllOfALongBlock) {
  Tone tone(0.25f);
  Effect plus(1.0f, 0.25f), twice(2.0f);
  rack.SetChains({{1, {{{10}}}}, {kMix, {{{11}}}}});
  rack.Add(1, tone);
  rack.Add(10, plus);
  rack.Add(11, twice);
  Press(1);
  Settles();
  std::vector<float> left(3 * kBlock + 7, 9.0f), right = left;
  const std::array out{left.data(), right.data()};
  rack.Play(out.data(), 2, static_cast<int>(left.size()), 0.0);
  EXPECT_EQ(std::ranges::count(left, 1.0f), std::ssize(left));
  EXPECT_EQ(std::ranges::count(right, 0.75f), std::ssize(right));
}

TEST_F(EffectsTest, OneThatIsOffIsPassedByInTheSameTime) {
  Click track;
  Effect late(1.0f, 0.0f, 100);
  rack.SetChains({{1, {{{10}}}}});
  rack.Add(1, track);
  rack.Add(10, late);
  rack.SetNotes(1, {{0, kTicksPerBeat, 60}, {kTicksPerBeat, kTicksPerBeat, 60}});
  rack.PlaySong(0);
  Hear(100);
  While([&] { rack.SetChains({{1, {{{10, false}}}}}); });
  Hear(400);
  EXPECT_EQ(Clicks(), (std::vector{100, 24100}));
  EXPECT_EQ(rack.latency().tracks, 100);
}

TEST_F(EffectsTest, WhatIsWrongWithOneThatIsOffIsNotHeard) {
  Tone tone(0.25f);
  Effect bad(std::numeric_limits<float>::quiet_NaN());
  rack.SetChains({{1, {{{10, false}}}}});
  rack.Add(1, tone);
  rack.Add(10, bad);
  Press(1);
  EXPECT_EQ(Settles(), (Sides{0.25f, 0.125f}));
}

// The promise in #2020 that tracks stay lined up.
TEST_F(EffectsTest, AllTracksWaitForTheLatest) {
  Click plain, through, instrument;
  Effect late(1.0f, 0.0f, 100), later(1.0f, 0.0f, 30), mix(1.0f, 0.0f, 7);
  instrument.setLatencySamples(0);
  rack.SetChains({{2, {{{10}, {11}}}}, {kMix, {{{12}}}}});
  rack.Add(1, plain);
  rack.Add(2, through);
  rack.Add(3, instrument);
  rack.Add(10, late);
  rack.Add(11, later);
  rack.Add(12, mix);
  for (const int track : {1, 2, 3}) rack.SetNotes(track, {{0, kTicksPerBeat, 60}});
  rack.PlaySong(0);
  Hear(10);
  EXPECT_EQ(Clicks(), (std::vector{137}));
  EXPECT_EQ(heard[0][137], 1.5f);
  EXPECT_EQ(rack.latency().tracks, 130);
  EXPECT_EQ(rack.latency().mix, 7);
}

TEST_F(EffectsTest, AnInstrumentCanBeLateToo) {
  Click plain;
  Tone late(0.25f, 100);
  rack.Add(1, plain);
  rack.Add(2, late);
  rack.SetNotes(1, {{0, kTicksPerBeat, 60}});
  rack.PlaySong(0);
  Hear(10);
  EXPECT_EQ(Clicks(), (std::vector{100}));
}

TEST_F(EffectsTest, TheMetronomeIsInTimeWithTheTracks) {
  Click track;
  Effect late(1.0f, 0.0f, 100), mix(0.0f, 0.0f, 28);
  rack.SetChains({{1, {{{10}}}}, {kMix, {{{11}}}}});
  rack.Add(1, track);
  rack.Add(10, late);
  rack.Add(11, mix);  // Which silences all but the metronome.
  rack.SetTimeline({.metronome = true});
  rack.PlaySong(0);
  Hear(10);
  ASSERT_FALSE(Clicks().empty());
  EXPECT_EQ(Clicks()[0], 129);  // It rises from nothing.
}

TEST_F(EffectsTest, NothingWaitsForMoreThanASecond) {
  Click plain;
  Tone track(0.0f, 60000);
  Effect mix(1.0f);
  mix.setLatencySamples(60000);
  rack.SetChains({{kMix, {{{10}}}}});
  rack.Add(1, plain);
  rack.Add(2, track);
  rack.Add(10, mix);
  EXPECT_EQ(rack.latency().tracks, 48000);
  EXPECT_EQ(rack.latency().mix, 48000);
  rack.SetNotes(1, {{0, kTicksPerBeat, 60}});
  rack.PlaySong(0);
  Hear(800);
  EXPECT_EQ(Clicks(), std::vector{48000});
}

TEST_F(EffectsTest, OneThatBecomesLaterThanASecondIsStillHeard) {
  Click track;
  Tone other(0.0f, 100);
  rack.Add(1, track);
  rack.Add(2, other);
  rack.SetNotes(1, {{4 * kTicksPerBeat, kTicksPerBeat, 60}});
  rack.PlaySong(0);
  Hear(10);
  track.setLatencySamples(60000);  // It only says so.
  rack.FollowLatency();
  Hear(1600);
  EXPECT_EQ(Clicks(), std::vector{4 * 24000});
}

TEST_F(EffectsTest, TheMetronomeWaitsForBothTheTracksAndTheMix) {
  Tone track(0.0f, 33600);
  Effect mix(0.0f);
  mix.setLatencySamples(33600);
  rack.SetChains({{kMix, {{{10}}}}});
  rack.Add(1, track);
  rack.Add(10, mix);
  rack.SetTimeline({.metronome = true});
  rack.PlaySong(0);
  Hear(1100);
  ASSERT_FALSE(Clicks().empty());
  EXPECT_EQ(Clicks()[0], 67201);
}

TEST_F(EffectsTest, AKeyIsWhereTheSongWasHeardThroughThem) {
  Tone tone(0.25f);
  Effect late(1.0f, 0.0f, 960), mix(1.0f, 0.0f, 1440);
  rack.SetChains({{1, {{{10}}}}, {kMix, {{{11}}}}});
  rack.Add(1, tone);
  rack.Add(10, late);
  rack.Add(11, mix);
  rack.PlaySong(0);
  std::array<float, 4800> left, right;
  const std::array out{left.data(), right.data()};
  rack.Play(out.data(), 2, 4800, 0.0);
  rack.Send(1, juce::MidiMessage::noteOn(1, 60, juce::uint8{100}).withTimeStamp(0.08));
  rack.Play(out.data(), 2, 4800, 0.1);
  std::vector<double> ticks;
  board.played.Take([&](const Played& played) { ticks.push_back(played.tick); });
  ASSERT_EQ(ticks.size(), 1u);
  EXPECT_NEAR(ticks[0], 0.03 * 2 * kTicksPerBeat, 0.1);  // Heard 50 ms late.
}

TEST_F(EffectsTest, FollowsOneThatBecomesLater) {
  Click plain, through;
  Effect late(1.0f);
  rack.SetChains({{2, {{{10}}}}});
  rack.Add(1, plain);
  rack.Add(2, through);
  rack.Add(10, late);
  for (const int track : {1, 2}) rack.SetNotes(track, {{4 * kTicksPerBeat, kTicksPerBeat, 60}});
  rack.PlaySong(0);
  Hear(10);
  late.BeLate(200);
  rack.FollowLatency();
  Hear(1600);
  EXPECT_EQ(Clicks(), (std::vector{4 * 24000 + 200}));
}

TEST_F(EffectsTest, IsReadyForAnotherRate) {
  Click plain, through;
  Effect late(1.0f, 0.0f, 100);
  Tone latest(0.25f, 60000);  // More than there is room for at the first.
  rack.SetChains({{2, {{{10}}}}});
  rack.Add(1, plain);
  rack.Add(2, through);
  rack.Add(3, latest);
  rack.Add(10, late);
  Hear(10);
  late.BeLate(300);
  rack.Prepare(96000, 32);
  heard = {};
  for (const int track : {1, 2}) rack.SetNotes(track, {{0, kTicksPerBeat, 60}});
  rack.PlaySong(0);
  Hear(1000);
  EXPECT_EQ(Clicks(), (std::vector{60000}));
}

// The promise in #2020 that nothing clicks.
TEST_F(EffectsTest, NothingClicksAsTheyComeAndGoAndMove) {
  rack.Prepare(48000, 48000);  // Or it gives up on a machine that is slow.
  Hum tone, other;
  Effect louder(1.2f, 0.0f, 300), quieter(0.8f, 0.0f, 100), plus(1.0f, 0.05f), mix(1.2f, 0.0f, 50);
  rack.Add(1, tone);
  rack.Add(2, other);
  Hear();
  const auto wait = [] { std::this_thread::sleep_for(std::chrono::milliseconds(20)); };
  While([&] {
    wait();
    Chains chains{{1, {{{10}, {11}, {12}}}}, {kMix, {{{13}}}}};
    rack.SetChains(chains);
    rack.Add(10, louder);
    wait();
    rack.Add(11, quieter);
    wait();
    rack.Add(12, plus);
    wait();
    rack.Add(13, mix);
    wait();
    chains[1].links = {{12}, {11}, {10}};  // In another order.
    rack.SetChains(chains);
    wait();
    chains[1].links[1].on = false;
    rack.SetChains(chains);
    wait();
    chains[1].links = {{12}, {11}};
    chains[2].links = {{10}};  // On another track.
    rack.SetChains(chains);
    wait();
    chains[kMix].silent = true;
    rack.SetChains(chains);
    wait();
    chains[kMix].silent = false;
    rack.SetChains(chains);
    wait();
    rack.Remove(10);
    wait();
    rack.Remove(13);
    wait();
    rack.SetChains({});
  });
  EXPECT_LT(Jump(), 0.5f / 50);
  EXPECT_GT(*std::ranges::max_element(heard[0]), 0.5f);
}

TEST_F(EffectsTest, OneThatHasCrashedSilencesWhatItIsOn) {
  Tone one(0.25f), two(0.5f);
  rack.Add(1, one);
  rack.Add(2, two);
  Press(1);
  Press(2);
  EXPECT_EQ(Settles(), (Sides{0.75f, 0.375f}));
  rack.SetChains({{1, {{}, true}}});
  EXPECT_EQ(Settles(), (Sides{0.5f, 0.25f}));
  rack.SetChains({{kMix, {{}, true}}});
  EXPECT_EQ(Settles(), (Sides{0.0f, 0.0f}));
  rack.SetTimeline({.metronome = true});
  rack.PlaySong(0);
  heard = {};
  Hear();
  EXPECT_FALSE(Clicks().empty());  // Which goes round the mix's effects.
}

// Or what rang as its last instrument went would be heard as the next one comes.
TEST_F(EffectsTest, StartAfreshWithANewInstrument) {
  for (const bool on : {true, false}) {
    SCOPED_TRACE(on);
    Tone one(0.25f), two(0.5f);
    Effect echo(1.0f, 0.0f, 2000);
    rack.SetChains({{1, {{{10, on}}}}});
    rack.Add(1, one);
    rack.Add(10, echo);
    Press(1);
    Settles();
    EXPECT_EQ(echo.resets, 0);
    While([&] {
      rack.Remove(1);
      rack.SetChains({{2, {{{10, on}}}}});
    });
    heard = {};
    rack.Add(2, two);
    Hear(100);
    EXPECT_TRUE(Clicks().empty());
    rack.Remove(2);
    rack.Remove(10);
  }
}

TEST_F(EffectsTest, SaysWhichIsRunning) {
  struct : testing::Instrument {
    using Instrument::Instrument;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override {
      running = board->audio.plugin;
    }
    Board* board;
    int running = 0;
  } effect{2, 2};
  effect.board = &board;
  Tone tone(0.25f);
  rack.SetChains({{1, {{{10}}}}});
  rack.Add(1, tone);
  rack.Add(10, effect);
  Hear();
  EXPECT_EQ(effect.running, 10);
}

TEST_F(EffectsTest, NothingAllocatesWhileTheyPlayOrChange) {
  Tone one(0.25f), two(0.5f);
  Effect late(1.0f, 0.0f, 100), plain(1.0f), mix(1.0f, 0.0f, 10);
  rack.Add(1, one);
  rack.Add(2, two);
  std::array<std::array<float, kBlock>, 2> audio;
  const std::array out{audio[0].data(), audio[1].data()};
  const auto play = [&] {
    for (int i = 0; i < 50; ++i) rack.Play(out.data(), 2, kBlock, 0.0);
  };
  play();
  rack.SetTimeline({.metronome = true});
  rack.PlaySong(0);
  rack.SetChains({{1, {{{10}, {11}}}}, {kMix, {{{12}}}}});
  rack.Add(10, late);
  rack.Add(11, plain);
  rack.Add(12, mix);
  EXPECT_EQ(audio::testing::AllocationsIn(play), 0);
  rack.SetChains({{1, {{{10, false}, {11, false}}}}, {kMix, {{{12}}, true}}});
  EXPECT_EQ(audio::testing::AllocationsIn(play), 0);
}

// As when a song with many of them is closed.
TEST_F(EffectsTest, RemovingManyWaitsOnceAtMostForAnOutputThatHasStopped) {
  Tone tone(0.25f);
  std::vector<std::unique_ptr<Effect>> effects;
  Chain chain;
  for (int i = 10; i < 30; ++i) chain.links.push_back({i});
  rack.SetChains({{1, chain}});
  rack.Add(1, tone);
  for (int i = 10; i < 30; ++i) rack.Add(i, *effects.emplace_back(std::make_unique<Effect>(1.0f)));
  Hear();
  const auto start = std::chrono::steady_clock::now();
  for (int i = 10; i < 30; ++i) rack.Remove(i);
  EXPECT_LT(std::chrono::steady_clock::now() - start, std::chrono::milliseconds(600));
}

// For the thread sanitizer.
TEST_F(EffectsTest, NothingPlaysOneThatWasRemovedWhileItPlayed) {
  Tone tone(0.25f);
  rack.Add(1, tone);
  Press(1);
  std::atomic<bool> done = false;
  std::thread audio([&] {
    while (!done) Hear();
  });
  for (int i = 0; i < 40; ++i) {
    auto effect = std::make_unique<Effect>(1.0f, 0.0f, i);
    rack.SetChains({{i % 2 == 0 ? kMix : 1, {{{10}}}}});
    rack.Add(10, *effect);
    rack.SetNotes(1, {});
    effect->setLatencySamples(i + 1);
    rack.FollowLatency();
    rack.SetChains({{1, {{{10, i % 3 == 0}}}}});
    rack.Remove(10);
  }
  done = true;
  audio.join();
}

}  // namespace
}  // namespace engine
