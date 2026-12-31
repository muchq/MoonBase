// What a rack changes by itself as the song plays.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <limits>
#include <vector>

#include "domains/media/libs/audio/testing/allocations.h"
#include "domains/media/libs/engine/chain.h"
#include "domains/media/libs/engine/curve.h"
#include "domains/media/libs/engine/rack.h"
#include "domains/media/libs/engine/testing/instrument.h"
#include "domains/media/libs/engine/testing/rack_test.h"

namespace engine {
namespace {

using testing::Effect;
using testing::kBlock;
using testing::kHalf;
using testing::Tone;

constexpr Tick kBeat = kTicksPerBeat;
constexpr int kBeatSamples = 24000;  // At 120.
constexpr int kBus = -20;

// Adds what its one parameter is to what it hears, or to nothing.
class Knob final : public testing::Instrument {
 public:
  explicit Knob(int in = 0)
      : Instrument(in == 0 ? BusesProperties().withOutput("Out", juce::AudioChannelSet::stereo())
                           : BusesProperties()
                                 .withInput("In", juce::AudioChannelSet::stereo())
                                 .withOutput("Out", juce::AudioChannelSet::stereo())),
        value(new juce::AudioParameterFloat({"value", 1}, "Value",
                                            juce::NormalisableRange<float>(0.0f, 1.0f), 0.0f)) {
    addParameter(value);
    addParameter(new juce::AudioParameterFloat(
        juce::ParameterID("fixed", 1), "Fixed", juce::NormalisableRange<float>(0.0f, 1.0f), 0.0f,
        juce::AudioParameterFloatAttributes().withAutomatable(false)));
  }
  void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override {
    if (const auto place = getPlayHead()->getPosition())
      beats.push_back(place->getPpqPosition().orFallback(-1));
    for (const auto event : midi) events.push_back(at + event.samplePosition);
    for (int c = 0; c < 2; ++c)
      for (int i = 0; i < audio.getNumSamples(); ++i) audio.addSample(c, i, value->get());
    starts.push_back(at);
    at += audio.getNumSamples();
  }

  juce::AudioParameterFloat* const value;
  std::vector<int> starts, events;  // In samples.
  std::vector<double> beats;
  int at = 0;
};

class AutomationTest : public testing::RackTest {
 protected:
  AutomationTest() { rack.Prepare(48000, kBlock); }

  // The left of what a rack plays.
  static std::vector<float> Play(Rack& of, int samples) {
    std::vector<float> left(static_cast<size_t>(samples)), right(left);
    for (int at = 0; at < samples; at += kBlock) {
      float* const out[] = {left.data() + at, right.data() + at};
      of.Play(out, 2, std::min(kBlock, samples - at), 0.0);
    }
    return left;
  }
  void HearSamples(int samples) { Hear((samples + kBlock - 1) / kBlock); }
};

TEST_F(AutomationTest, VolumeAndPanFollowTheSong) {
  Tone tone(0.5f);
  rack.Add(1, tone);
  rack.SetCurves(1, {.volume = {{0, 0.0f}, {2 * kBeat, static_cast<float>(2 * kHalf)}},
                     .pan = {{kBeat, 0.0f}, {kBeat, -1.0f}}});
  Press(1);
  rack.PlaySong(0);
  HearSamples(3 * kBeatSamples);
  EXPECT_EQ(heard[0][0], 0.5f);
  EXPECT_NEAR(heard[0][kBeatSamples], 0.25f, 1e-4f);
  EXPECT_NEAR(heard[0][2 * kBeatSamples + kBeatSamples / 2], 0.125f, 1e-4f);
  EXPECT_GT(heard[1][kBeatSamples - 1], 0.1f);
  EXPECT_EQ(heard[1][kBeatSamples * 2], 0.0f);
  EXPECT_LT(Jump(), 0.5f / 480 + 0.0001f);  // Even at the step.
}

TEST_F(AutomationTest, TheRestOfTheMixIsAsItWasSet) {
  Tone tone(0.5f);
  rack.Add(1, tone);
  rack.SetMix(1, {.volume = -20.0, .pan = -1.0});
  rack.SetCurves(1, {.volume = {{0, static_cast<float>(kHalf)}}});
  Press(1);
  EXPECT_NEAR(Settles()[0], 0.25f, 1e-5f);  // And not only once the song has begun.
  EXPECT_EQ(heard[1].back(), 0.0f);
  rack.SetMix(1, {.volume = -20.0, .mute = true});
  EXPECT_EQ(Settles()[0], 0.0f);
  rack.SetMix(1, {.volume = -20.0});
  EXPECT_NEAR(Settles()[1], 0.125f, 1e-5f);
  rack.SetCurves(1, {});
  EXPECT_NEAR(Settles()[0], 0.05f, 1e-5f);
}

TEST_F(AutomationTest, ABusHasItsOwn) {
  Tone tone(0.5f);
  rack.SetChains({{1, {.out = {kBus}}}, {kBus, {.bus = true}}});
  rack.SetCurves(kBus, {.volume = {{0, 0.0f}, {kBeat, 0.0f}, {kBeat, Mix::kQuietest}}});
  rack.Add(1, tone);
  Press(1);
  rack.PlaySong(0);
  HearSamples(2 * kBeatSamples);
  EXPECT_EQ(heard[0][kBeatSamples - 1], 0.5f);
  EXPECT_EQ(heard[0].back(), 0.0f);
}

TEST_F(AutomationTest, OneOutputHasTheLouderSide) {
  Tone tone(0.5f, 0, 1);
  rack.Add(1, tone);
  rack.SetCurves(1, {.pan = {{0, -1.0f}, {kBeat, 1.0f}}});
  Press(1);
  rack.PlaySong(0);
  for (int i = 0; i < kBeatSamples / kBlock; ++i) {
    std::array<float, kBlock> audio;
    float* const out[] = {audio.data()};
    rack.Play(out, 1, kBlock, 0.0);
    ASSERT_EQ(audio[0], 0.5f);
  }
}

TEST_F(AutomationTest, ATrackFadesInOutAndGoesWithoutAClick) {
  Tone tone(0.5f);
  rack.Add(1, tone);
  rack.SetCurves(1, {.volume = {{0, 0.0f}, {8 * kBeat, -6.0f}}});
  Press(1);
  rack.PlaySong(0);
  Hear(100);
  While([&] { rack.SetChains({{1, {.silent = true}}}); });
  EXPECT_EQ(heard[0].back(), 0.0f);
  While([&] { rack.SetChains({}); });
  EXPECT_GT(heard[0].back(), 0.3f);
  While([&] { rack.Remove(1); });
  EXPECT_LT(Jump(), 0.5f / 480 + 0.0001f);
}

TEST_F(AutomationTest, EachMeterShowsWhatIsHeard) {
  Tone tone(0.5f);
  rack.Add(1, tone);
  rack.SetCurves(1, {.volume = {{0, static_cast<float>(kHalf)}}});
  Press(1);
  Hear();
  EXPECT_NEAR(board.PeakOf(1).load(), 0.25f, 1e-5f);
}

TEST_F(AutomationTest, AParameterLandsOnItsSample) {
  Knob knob;
  rack.Add(1, knob);
  rack.SetTimeline({.tempo = {{0, 120}, {kBeat, 97.3}}});
  const Tick last = 2 * kBeat;
  rack.SetCurves(1,
                 {.parameters = {{"value", {{100, 0.25f}, {100, 0.5f}, {last, 0.5f}, {last, 1}}}}});
  rack.PlaySong(0);
  HearSamples(3 * kBeatSamples);
  const Samples samples;
  const TempoMap tempo({{0, 120}, {kBeat, 97.3}});
  const auto first = static_cast<size_t>(samples.Of(tempo.SecondsAt(100))),
             second = static_cast<size_t>(samples.Of(tempo.SecondsAt(static_cast<double>(last))));
  ASSERT_NE(second % kBlock, 0u);
  EXPECT_EQ(heard[0][0], 0.25f);
  EXPECT_EQ(heard[0][first - 1], 0.25f);
  EXPECT_EQ(heard[0][first], 0.5f);
  EXPECT_EQ(heard[0][second - 1], 0.5f);
  EXPECT_EQ(heard[0][second], 1.0f);
}

TEST_F(AutomationTest, AParameterFollowsTheLoop) {
  Knob knob;
  rack.Add(1, knob);
  rack.SetTimeline({.loop = Loop{0, kBeat}});
  rack.SetCurves(1, {.parameters = {{"value", {{0, 0.0f}, {kBeat, 1.0f}}}}});
  rack.PlaySong(0);
  HearSamples(3 * kBeatSamples);
  for (const int pass : {0, 1, 2}) {
    const auto at = static_cast<size_t>(pass * kBeatSamples);
    EXPECT_EQ(heard[0][at], 0.0f);
    EXPECT_NEAR(heard[0][at + kBeatSamples / 2], 0.5f, 0.003f);
    EXPECT_GT(heard[0][at + kBeatSamples - 1], 0.99f);
  }
}

// Only a plug-in that moves is asked for less at once, and its notes and its place are right then.
TEST_F(AutomationTest, OnlyWhatMovesPlaysInParts) {
  Knob moves, stays;
  rack.Prepare(48000, 512);
  rack.Add(1, moves);
  rack.Add(2, stays);
  const Curve curve{{0, 0.0f}, {kBeat, 1.0f}};
  rack.SetCurves(1, {.volume = curve, .parameters = {{"value", curve}}});
  rack.SetCurves(2, {.volume = curve});
  rack.SetNotes(1, {{0, 100, 60}, {101, 50, 62}});
  rack.PlaySong(0);
  std::vector<float> left(512), right(512);
  float* const out[] = {left.data(), right.data()};
  for (int i = 0; i < 20; ++i) rack.Play(out, 2, 512, i * 512 / 48000.0);
  EXPECT_EQ(stays.starts.size(), 20u);
  EXPECT_EQ(moves.starts.size(), 160u);
  const Samples samples;
  const TempoMap tempo;
  std::vector<int> expected;
  for (const int tick : {0, 100, 101, 151})
    expected.push_back(static_cast<int>(samples.Of(tempo.SecondsAt(tick))));
  EXPECT_EQ(moves.events, expected);
  for (size_t i = 0; i < moves.starts.size(); ++i)
    ASSERT_NEAR(moves.beats[i], moves.starts[i] / 24000.0, 1e-9);
  for (size_t i = 0; i < stays.starts.size(); ++i)
    ASSERT_NEAR(stays.beats[i], stays.starts[i] / 24000.0, 1e-9);
}

TEST_F(AutomationTest, WhatDoesNotMoveCanBeTurnedByHandOnlyWhileTheSongStandsStill) {
  Knob knob;
  rack.Add(1, knob);
  rack.SetCurves(1, {.parameters = {{"value", {{0, 0.25f}}}, {"other", {{0, 1.0f}}}}});
  *knob.value = 0.75f;
  EXPECT_EQ(Settles()[0], 0.75f);
  rack.PlaySong(0);
  EXPECT_EQ(Settles()[0], 0.25f);
  *knob.value = 0.75f;
  EXPECT_EQ(Settles()[0], 0.25f);
  rack.SetCurves(1, {});
  *knob.value = 0.75f;
  EXPECT_EQ(Settles()[0], 0.75f);
}

// Whatever comes before it makes the sound that it changes late.
TEST_F(AutomationTest, VolumeChangesTheSoundOfItsPlaceHoweverLateThatIs) {
  constexpr int kLate = 1000;
  for (const int owner : {1, kBus}) {
    SCOPED_TRACE(owner);
    Board other_board{};
    Rack other(other_board);
    other.Prepare(48000, kBlock);
    Tone tone(0.5f);
    Effect late(1.0f, 0.0f, kLate);
    other.SetChains({{1, {.links = {{10}}, .out = {kBus}}}, {kBus, {.bus = true}}});
    other.SetCurves(owner, {.volume = {{kBeat, 0.0f}, {kBeat, Mix::kQuietest}}});
    other.Add(1, tone);
    other.Add(10, late);
    other.SetNotes(1, {{0, 8 * kBeat}});
    other.PlaySong(0);
    const auto left = Play(other, kBeatSamples + 2 * kLate);
    const auto step = static_cast<size_t>(kBeatSamples + kLate);
    EXPECT_EQ(left[kLate - 1], 0.0f);
    EXPECT_EQ(left[kLate], 0.5f);
    EXPECT_EQ(left[step - 1], 0.5f);
    EXPECT_LT(left[step], 0.5f);
    EXPECT_EQ(left.back(), 0.0f);
  }
}

TEST_F(AutomationTest, AnEffectIsTurnedAsTheSoundOfThatPlaceComesToIt) {
  constexpr int kLate = 1000;
  for (const int owner : {1, kBus, kMix}) {
    SCOPED_TRACE(owner);
    Board other_board{};
    Rack other(other_board);
    other.Prepare(48000, kBlock);
    Tone tone(0.25f);
    Effect first(1.0f, 0.0f, kLate), second(1.0f, 0.0f, kLate);
    Knob knob(2);
    Chains chains{{1, {.links = {{10}}, .out = {kBus}}}, {kBus, {.bus = true}}};
    auto& links = chains[owner].links;
    links.push_back({11});
    links.push_back({12});
    other.SetChains(chains);
    other.SetTimeline({.loop = Loop{0, 2 * kBeat}});
    other.SetCurves(12, {.parameters = {{"value", {{0, 0.5f}, {kBeat, 0.5f}, {kBeat, 0.0f}}}}});
    other.Add(1, tone);
    other.Add(10, first);
    other.Add(11, second);
    other.Add(12, knob);
    other.PlaySong(0);
    const auto left = Play(other, 5 * kBeatSamples);
    for (const int beat : {1, 2, 3, 4}) {
      const auto at = static_cast<size_t>(beat * kBeatSamples + 2 * kLate);
      EXPECT_EQ(left[at - 1], beat % 2 == 1 ? 0.5f : 0.0f) << beat;
      EXPECT_EQ(left[at], beat % 2 == 1 ? 0.0f : 0.5f) << beat;
    }
  }
}

// What it hears by then is from before the song stopped, and then from after.
TEST_F(AutomationTest, NothingMovesPastWhereTheSongStopped) {
  constexpr int kLate = 1000;
  Tone tone(0.0f);
  Effect late(1.0f, 0.0f, kLate);
  Knob knob(2);
  rack.SetChains({{1, {{{10}, {11}}}}});
  rack.SetCurves(11, {.parameters = {{"value", {{0, 0.5f}, {kBeat, 0.5f}, {kBeat, 1.0f}}}}});
  rack.Add(1, tone);
  rack.Add(10, late);
  rack.Add(11, knob);
  rack.PlaySong(kBeat - 100);  // Which is 2500 samples.
  Hear(2496 / kBlock);
  EXPECT_EQ(heard[0].back(), 0.5f);
  rack.StopSong();
  EXPECT_EQ(Settles()[0], 0.5f);
}

TEST_F(AutomationTest, KeepsItsPlaceInTheSongAtAnotherTempo) {
  Knob knob;
  rack.Add(1, knob);
  rack.SetCurves(1, {.parameters = {{"value", {{kBeat, 0.0f}, {kBeat, 1.0f}}}}});
  rack.SetTimeline({.tempo = {{0, 240}}});
  rack.PlaySong(0);
  HearSamples(kBeatSamples);
  EXPECT_EQ(heard[0][kBeatSamples / 2 - 1], 0.0f);
  EXPECT_EQ(heard[0][kBeatSamples / 2], 1.0f);
}

// There can be thousands of those, and none is meant to be.
TEST_F(AutomationTest, LeavesAloneWhatAPluginDoesNotOffer) {
  Knob knob;
  rack.Add(1, knob);
  rack.SetCurves(1, {.parameters = {{"fixed", {{0, 1.0f}}}, {"value", {{0, 0.5f}}}}});
  rack.PlaySong(0);
  Hear();
  EXPECT_EQ(knob.getParameters()[1]->getValue(), 0.0f);
  EXPECT_EQ(heard[0].back(), 0.5f);
}

TEST_F(AutomationTest, APluginThatGoesWrongCanStillBeMuted) {
  Tone wrong(std::numeric_limits<float>::infinity());
  rack.Add(1, wrong);
  rack.SetMix(1, {.mute = true});
  rack.SetCurves(1, {.volume = {{0, 0.0f}}});
  Press(1);
  EXPECT_EQ(Settles()[0], 0.0f);
}

TEST_F(AutomationTest, KeepsItsCurvesOnlyIfItReturns) {
  Knob knob;
  rack.Add(1, knob);
  rack.SetCurves(1, {.parameters = {{"value", {{0, 0.25f}}}}});
  rack.PlaySong(0);
  EXPECT_EQ(Settles()[0], 0.25f);
  for (const bool returns : {true, false}) {
    While([&] { rack.Remove(1, returns); });
    *knob.value = 0.75f;
    rack.Add(1, knob);
    EXPECT_EQ(Settles()[0], returns ? 0.25f : 0.75f);
  }
}

TEST_F(AutomationTest, NothingAllocatesAsItMoves) {
  rack.Prepare(48000, 512);
  Knob one, two(2);
  one.starts.reserve(100000), one.beats.reserve(100000), one.events.reserve(100000);
  two.starts.reserve(100000), two.beats.reserve(100000);
  rack.SetChains({{1, {{{10}}}}});
  rack.SetTimeline({.loop = Loop{0, kBeat}});
  const Curve curve{{0, 0.0f}, {kBeat, 1.0f}};
  for (const int number : {1, 10})
    rack.SetCurves(number, {.volume = curve, .pan = curve, .parameters = {{"value", curve}}});
  rack.Add(1, one);
  rack.Add(10, two);
  rack.SetNotes(1, {{0, 100, 60}, {300, 100, 62}});
  rack.PlaySong(0);
  std::vector<float> left(512), right(512);
  float* const out[] = {left.data(), right.data()};
  rack.Play(out, 2, 512, 0.0);
  EXPECT_EQ(audio::testing::AllocationsIn([&] {
              for (int i = 0; i < 200; ++i) rack.Play(out, 2, 512, i * 512 / 48000.0);
            }),
            0);
}

}  // namespace
}  // namespace engine
