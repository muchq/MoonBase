// What a rack changes by itself as the song plays.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <utility>
#include <vector>

#include "domains/media/libs/audio/testing/allocations.h"
#include "domains/media/libs/engine/chain.h"
#include "domains/media/libs/engine/curve.h"
#include "domains/media/libs/engine/nonblocking.h"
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
    const MayBlock may_block;  // For what the test writes down.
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

TEST_F(AutomationTest, TheMixHasItsOwnAfterItsEffects) {
  Tone tone(0.5f);
  Effect plus(1.0f, 0.5f);
  rack.SetChains({{kMix, {{{10}}}}});
  rack.Add(1, tone);
  rack.Add(10, plus);
  Press(1);
  Hear(100);
  EXPECT_EQ(heard[0].back(), 1.0f);
  rack.SetMix(kMix, {.volume = kHalf});
  EXPECT_NEAR(Settles()[0], 0.5f, 1e-5f);
  EXPECT_LT(Jump(), 1.0f / 480 + 0.0001f);
  rack.SetMix(kMix, {.pan = -1.0});
  EXPECT_EQ(Settles()[0], 1.0f);
  EXPECT_EQ(heard[1].back(), 0.0f);
  rack.SetMix(kMix, {});
  rack.SetCurves(kMix, {.volume = {{0, 0.0f}, {kBeat, 0.0f}, {2 * kBeat, Mix::kQuietest}}});
  rack.PlaySong(0);
  const auto left = Play(rack, 3 * kBeatSamples);
  EXPECT_EQ(left[kBeatSamples - 1], 1.0f);
  EXPECT_NEAR(left[kBeatSamples * 3 / 2], juce::Decibels::decibelsToGain(-30.0f), 1e-3f);
  EXPECT_EQ(left.back(), 0.0f);
}

// At the place of the sound that comes out of the last effect.
TEST_F(AutomationTest, TheMixChangesTheSoundOfItsPlace) {
  Tone tone(0.5f);
  Effect late(1.0f, 0.0f, 100), later(1.0f, 0.0f, 1000);
  rack.SetChains({{1, {{{10}}}}, {kMix, {{{11}}}}});
  rack.SetCurves(kMix, {.volume = {{kBeat, 0.0f}, {kBeat, Mix::kQuietest}}});
  rack.Add(1, tone);
  rack.Add(10, late);
  rack.Add(11, later);
  Press(1);
  rack.PlaySong(0);
  const auto left = Play(rack, 2 * kBeatSamples);
  EXPECT_EQ(left[kBeatSamples + 1099], 0.5f);
  EXPECT_LT(left[kBeatSamples + 1100], 0.5f);
  EXPECT_EQ(left.back(), 0.0f);
}

TEST_F(AutomationTest, TheMixCanBeTurnedOnOneOutput) {
  Tone tone(0.5f, 0, 1);
  rack.Add(1, tone);
  rack.SetMix(kMix, {.volume = kHalf});
  Press(1);
  std::array<float, kBlock> audio;
  float* const out[] = {audio.data()};
  rack.Play(out, 1, kBlock, 0.0);
  EXPECT_NEAR(audio.back(), 0.25f, 1e-5f);
}

// Nor are the files of the tracks any quieter.
TEST_F(AutomationTest, TheMixLeavesTheMetronomeAndTheTapsAlone) {
  Tone tone(0.5f);
  rack.Add(1, tone);
  rack.SetMix(kMix, {.volume = Mix::kQuietest});
  rack.SetTimeline({.metronome = true});
  Press(1);
  rack.PlaySong(0);
  std::array<std::array<float, kBlock>, 2> tapped;
  float* const to[] = {tapped[0].data(), tapped[1].data()};
  const Rack::Tap tap{1, to};
  Hear(1, {&tap, 1});
  EXPECT_FALSE(Clicks().empty());
  EXPECT_EQ(tapped[0].back(), 0.5f);
}

TEST_F(AutomationTest, ASendFollowsItsOwnCurveAndTheVolume) {
  Tone tone(0.5f);
  rack.SetChains({{1,
                   {.out = {kMix, 0.0f},
                    .sends = {{kBus, 1.0f, {{0, 0.0f}, {kBeat, 0.0f}, {kBeat, -20.0f}}}}}},
                  {kBus, {.bus = true}}});
  rack.Add(1, tone);
  Press(1);
  rack.PlaySong(0);
  auto left = Play(rack, 2 * kBeatSamples);
  EXPECT_EQ(left[kBeatSamples - 1], 0.5f);
  EXPECT_NEAR(left.back(), 0.05f, 1e-5f);
  rack.SetMix(1, {.volume = kHalf});
  EXPECT_NEAR(Play(rack, kBeatSamples).back(), 0.025f, 1e-5f);
  rack.SetCurves(1, {.volume = {{0, 0.0f}}});
  EXPECT_NEAR(Play(rack, kBeatSamples).back(), 0.05f, 1e-5f);
  rack.SetMix(1, {.mute = true});
  EXPECT_EQ(Play(rack, kBeatSamples).back(), 0.0f);
}

TEST_F(AutomationTest, ASendGoesInALineBetweenItsPoints) {
  Tone tone(0.5f);
  rack.SetChains({{1, {.out = {kMix, 0.0f}, .sends = {{kBus, 1.0f, {{0, 0.0f}, {kBeat, -40.0f}}}}}},
                  {kBus, {.bus = true}}});
  rack.Add(1, tone);
  Press(1);
  rack.PlaySong(0);
  const auto left = Play(rack, kBeatSamples);
  EXPECT_NEAR(left[kBeatSamples / 2], 0.05f, 1e-4f);
  for (size_t i = 1; i < left.size(); ++i) ASSERT_LE(left[i], left[i - 1]);
}

// Of a tempo that it didn't begin with too.
TEST_F(AutomationTest, ASendKeepsItsPlaceInTheSongAtAnotherTempo) {
  Tone tone(0.5f);
  rack.SetChains({{1,
                   {.out = {kMix, 0.0f},
                    .sends = {{kBus, 1.0f, {{0, 0.0f}, {kBeat, 0.0f}, {kBeat, -60.0f}}}}}},
                  {kBus, {.bus = true}}});
  rack.Add(1, tone);
  rack.SetTimeline({.tempo = {{0, 60}}});
  Press(1);
  rack.PlaySong(0);
  const auto left = Play(rack, 3 * kBeatSamples);
  EXPECT_EQ(left[2 * kBeatSamples - 1], 0.5f);
  EXPECT_LT(left[2 * kBeatSamples], 0.5f);
}

TEST_F(AutomationTest, TheCurveOfASendComesAndGoesAndNothingIsHeardOfIt) {
  Tone tone(0.5f);
  const auto sends = [&](const Send& send) {
    rack.SetChains({{1, {.out = {kMix, 0.0f}, .sends = {send}}}, {kBus, {.bus = true}}});
  };
  sends({kBus, 0.1f});
  rack.Add(1, tone);
  Press(1);
  Hear(100);
  EXPECT_NEAR(heard[0].back(), 0.05f, 1e-6f);
  for (auto& side : heard) side.clear();
  for (const Send& send : {Send{kBus, 1.0f, {{0, -20.0f}}}, Send{kBus, 0.1f}}) {
    sends(send);
    Hear(100);
    EXPECT_NEAR(std::ranges::min(heard[0]), 0.05f, 1e-5f);
    EXPECT_NEAR(std::ranges::max(heard[0]), 0.05f, 1e-5f);
  }
  sends({kBus, 0.0f});
  EXPECT_EQ(Settles()[0], 0.0f);
  sends({kBus, 1.0f, {{0, 0.0f}}});
  EXPECT_EQ(Settles()[0], 0.5f);
  sends({kBus, 0.0f});
  EXPECT_EQ(Settles()[0], 0.0f);
  EXPECT_LT(Jump(), 2 * 0.5f / 480 + 0.0001f);
}

TEST_F(AutomationTest, AClosedSendStaysSilentAsItsCurveComesAndGoes) {
  Tone tone(0.5f);
  rack.Add(1, tone);
  Press(1);
  for (const Curve& curve : {Curve(), Curve{{0, 0.0f}}, Curve()}) {
    rack.SetChains(
        {{1, {.out = {kMix, 0.0f}, .sends = {{kBus, 0.0f, curve}}}}, {kBus, {.bus = true}}});
    Hear(100);
    EXPECT_EQ(std::ranges::max(heard[0]), 0.0f);
  }
}

TEST_F(AutomationTest, ASendIsSoonAsQuietAsItWasBeforeItsCurve) {
  Tone tone(0.5f);
  const auto sends = [&](const Send& send, bool silent) {
    rack.SetChains(
        {{1, {.silent = silent, .out = {kMix, 0.0f}, .sends = {send}}}, {kBus, {.bus = true}}});
  };
  rack.Add(1, tone);
  Press(1);
  for (const bool silent : {false, true}) {
    sends({kBus, 1.0f, {{0, 0.0f}}}, false);
    Hear(100);
    EXPECT_EQ(heard[0].back(), 0.5f);
    heard = {};
    sends({kBus, 0.01f}, silent);
    Hear(20);
    EXPECT_NEAR(heard[0].back(), silent ? 0.0f : 0.005f, 1e-6f);
    EXPECT_LT(Jump(), 2 * 0.5f / 480 + 0.0001f);
  }
}

TEST_F(AutomationTest, EachSendFollowsItsOwnCurve) {
  Tone one(0.5f), two(0.5f);
  rack.SetChains(
      {{1, {.out = {kMix, 0.0f}, .sends = {{kBus, 1.0f, {{0, -20.0f}}}, {4, 0.5f}}}},
       {2, {.out = {kMix, 0.0f}, .sends = {{kBus, 1.0f, {{0, -40.0f}}}, {4, 1.0f, {{0, 0.0f}}}}}},
       {kBus, {.bus = true}},
       {4, {.bus = true, .out = {kMix, 0.1f}}}});
  rack.Add(1, one);
  rack.Add(2, two);
  Press(1);
  EXPECT_NEAR(Settles()[0], 0.05f + 0.025f, 1e-5f);
  rack.Remove(1);
  Press(2);
  EXPECT_NEAR(Settles()[0], 0.005f + 0.05f, 1e-5f);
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
  rack.SetCurves(1, {.volume = {{0, 0.0f}, {900 * kBeat, -6.0f}}});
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
TEST_F(AutomationTest, SaysOnceThatACurveHasMovedAPlugin) {
  Knob knob, other;
  rack.Prepare(48000, 512);
  rack.Add(1, knob);
  rack.Add(2, other);
  rack.SetCurves(1, {.parameters = {{"value", {{0, 0.9f}}}}});
  rack.SetCurves(2, {.volume = {{0, 0.0f}}});
  std::vector<float> left(512), right(512);
  float* const out[] = {left.data(), right.data()};
  const auto play = [&] { rack.Play(out, 2, 512, 0.0); };
  play();
  EXPECT_FALSE(rack.TakeMoved(1));  // Not while the song stands still.
  rack.PlaySong(0);
  play();
  EXPECT_TRUE(rack.TakeMoved(1));
  EXPECT_FALSE(rack.TakeMoved(2));
  play();
  EXPECT_FALSE(rack.TakeMoved(1));  // It is there already.
  EXPECT_FALSE(rack.TakeMoved(3));
}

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

// What waits for a later track is still to be made as loud as it should be.
TEST_F(AutomationTest, ACurveComesAndGoesWithoutAClickOnATrackThatWaits) {
  Tone tone(0.5f), other(0.0f);
  Effect late(1.0f, 0.0f, 1000);
  rack.SetChains({{2, {{{10}}}}});
  rack.Add(1, tone);
  rack.Add(2, other);
  rack.Add(10, late);
  rack.SetMix(1, {.volume = -20.0});
  Press(1);
  Hear(100);
  EXPECT_NEAR(heard[0].back(), 0.05f, 1e-6f);
  for (auto& side : heard) side.clear();
  for (const Curve& curve : {Curve{{0, -20.0f}}, Curve()}) {
    rack.SetCurves(1, {.volume = curve});
    Hear(100);
    EXPECT_NEAR(std::ranges::min(heard[0]), 0.05f, 1e-6f);
    EXPECT_NEAR(std::ranges::max(heard[0]), 0.05f, 1e-6f);
  }
  rack.SetCurves(1, {.volume = {{0, 0.0f}}});
  Hear(100);
  EXPECT_EQ(heard[0].back(), 0.5f);
  While([&] { rack.Remove(1); });
  EXPECT_EQ(heard[0].back(), 0.0f);
  EXPECT_LT(Jump(), 0.5f / 480 + 0.0001f);
}

// Of a bus or a track that sends to several, each may wait for something else.
TEST_F(AutomationTest, EachWayOutChangesTheSoundOfItsPlace) {
  Tone tone(0.5f), other(0.0f);
  Effect late(1.0f, 0.0f, 1000);
  rack.SetChains(
      {{1, {.sends = {{kBus}}}}, {2, {.links = {{10}}, .out = {kBus}}}, {kBus, {.bus = true}}});
  rack.SetCurves(1, {.volume = {{kBeat, 0.0f}, {kBeat, Mix::kQuietest}}});
  rack.Add(1, tone);
  rack.Add(2, other);
  rack.Add(10, late);
  Press(1);
  rack.PlaySong(0);
  const auto left = Play(rack, 2 * kBeatSamples);
  EXPECT_EQ(left[kBeatSamples + 999], 1.0f);
  EXPECT_LT(left[kBeatSamples + 1000], 1.0f);
  EXPECT_EQ(left.back(), 0.0f);
}

TEST_F(AutomationTest, ATrackThatComesAsTheSongPlaysIsAsLoudAsItsCurveSays) {
  Tone tone(0.5f), other(0.0f);
  rack.Add(2, other);
  rack.PlaySong(0);
  for (const auto& [volume, level] :
       {std::pair{static_cast<float>(Mix::kQuietest), 0.0f}, {0.0f, 0.5f}}) {
    Hear(10);
    heard[0].clear();
    rack.SetCurves(1, {.volume = {{0, volume}}});
    rack.Add(1, tone);
    Press(1);
    Hear(10);
    EXPECT_EQ(std::ranges::minmax(heard[0]).min, level);
    EXPECT_EQ(std::ranges::minmax(heard[0]).max, level);
    While([&] { rack.Remove(1); });
  }
}

// As a fade does that is still on its way as the song stops.
TEST_F(AutomationTest, VolumeStaysWhereTheSongStoppedAtAnyTempo) {
  Tone tone(0.5f);
  rack.Add(1, tone);
  rack.SetCurves(
      1, {.volume = {
              {0, 0.0f}, {4 * kBeat, -20.0f}, {5 * kBeat, -20.0f}, {5 * kBeat, Mix::kQuietest}}});
  Press(1);
  rack.PlaySong(0);
  HearSamples(3 * kBeatSamples);
  rack.StopSong();
  const float stopped = 0.5f * std::pow(10.0f, -15.0f / 20);
  Press(1);
  EXPECT_NEAR(Settles()[0], stopped, 1e-5f);
  for (const double bpm : {30.0, 960.0}) {
    rack.SetTimeline({.tempo = {{0, bpm}}});
    EXPECT_NEAR(Settles()[0], stopped, 1e-5f) << bpm;
  }
}

TEST_F(AutomationTest, WhatIsLateKeepsItsPlaceAsTheTempoChanges) {
  Tone tone(0.0f);
  Effect late(1.0f, 0.0f, 3000);
  Knob knob(2);
  rack.SetChains({{1, {{{10}, {11}}}}});
  rack.SetCurves(11, {.parameters = {{"value", {{kBeat, 0.0f}, {kBeat, 1.0f}}}}});
  rack.Add(1, tone);
  rack.Add(10, late);
  rack.Add(11, knob);
  rack.PlaySong(2 * kBeat);
  HearSamples(2 * kBeatSamples);
  EXPECT_EQ(heard[0].back(), 1.0f);
  for (auto& side : heard) side.clear();
  rack.SetTimeline({.tempo = {{0, 30}}});
  HearSamples(5000);
  EXPECT_EQ(std::ranges::min(heard[0]), 1.0f);
}

// A song that ended with a fade begins again with all of its first note.
TEST_F(AutomationTest, WhereThereIsNoSoundItNeedNotChangeGently) {
  Tone tone(0.5f);
  rack.Add(1, tone);
  rack.SetNotes(1, {{8, kBeat}});  // In the block that begins with sample 192.
  rack.SetCurves(1, {.volume = {{4 * kBeat, 0.0f}, {4 * kBeat, Mix::kQuietest}}});
  rack.PlaySong(5 * kBeat);
  Hear(10);
  rack.PlaySong(0);
  const auto left = Play(rack, 640);
  EXPECT_EQ(left[191], 0.0f);
  EXPECT_EQ(left[192], 0.5f);
}

TEST_F(AutomationTest, AnotherOutputBeginsAsLoudAsItShouldBe) {
  Tone tone(0.5f);
  rack.Add(1, tone);
  for (const bool moves : {false, true}) {
    SCOPED_TRACE(moves);
    rack.SetMix(1, {});
    rack.SetCurves(1, {});
    Press(1);
    EXPECT_EQ(Settles()[0], 0.5f);
    if (moves)
      rack.SetCurves(1, {.volume = {{0, static_cast<float>(kHalf)}}});
    else
      rack.SetMix(1, {.volume = kHalf});
    rack.Prepare(44100, kBlock);
    Press(1);
    EXPECT_NEAR(Play(rack, kBlock).front(), 0.25f, 1e-6f);
  }
}

// So an export of the whole song has the samples of playing from anywhere in it.
TEST_F(AutomationTest, IsTheSameWhereverTheSongBegins) {
  constexpr Tick kFrom = 7;
  constexpr int kBefore = 175;  // Samples.
  const Curve ramp{{0, 0.0f}, {4 * kBeat, 1.0f}};
  const auto play = [&](double from, int samples) {
    Board other_board{};
    Rack other(other_board);
    other.Prepare(48000, kBlock);
    Tone tone(0.5f);
    Knob knob(2);
    other.SetChains({{1, {{{10}}}}});
    other.SetCurves(1, {.volume = {{0, 0.0f}, {4 * kBeat, -20.0f}}});
    other.SetCurves(10, {.parameters = {{"value", ramp}}});
    other.Add(1, tone);
    other.Add(10, knob);
    other.Send(1, juce::MidiMessage::noteOn(1, 60, juce::uint8{100}));
    other.PlaySong(from);
    return Play(other, samples);
  };
  const auto all = play(0, kBeatSamples), some = play(kFrom, kBeatSamples - kBefore);
  for (size_t i = 0; i < some.size(); ++i) ASSERT_EQ(some[i], all[i + kBefore]) << i;
}

// Both limits on how late something is at once, in short blocks.
TEST_F(AutomationTest, KnowsThePlaceOfTheLatestSound) {
  constexpr int kShort = 16, kLate = 40000;
  rack.Prepare(48000, kShort);
  Tone tone(0.0f);
  Effect first(1.0f), second(1.0f);
  Knob knob(2);
  first.setLatencySamples(kLate);
  second.setLatencySamples(kLate);
  rack.SetChains({{1, {{{10}}}}, {kMix, {{{11}, {12}}}}});
  rack.SetCurves(12, {.parameters = {{"value", {{0, 0.0f}, {1, 0.0f}, {1, 0.5f}}}}});
  rack.Add(1, tone);
  rack.Add(10, first);
  rack.Add(11, second);
  rack.Add(12, knob);
  rack.PlaySong(0);
  Hear((2 * kLate + 1000) / kBlock);
  EXPECT_EQ(heard[0].back(), 0.5f);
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
    While([&] { returns ? rack.TakeOut(1) : rack.Remove(1); });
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
