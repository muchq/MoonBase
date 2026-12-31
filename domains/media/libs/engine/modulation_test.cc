// What plug-ins of a rack move of each other.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <span>
#include <tuple>
#include <utility>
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
using testing::Hum;
using testing::kBlock;
using testing::Tone;
using enum Signal::To;

constexpr Tick kBeat = kTicksPerBeat;
constexpr int kBeatSamples = 24000;  // At 120.
constexpr int kBus = -20;
constexpr int kStep = TimedCurve::kStep;

// Plays `of` on its second output, by the samples since the last key was pressed. The first has 1.
class Envelope final : public testing::Instrument {
 public:
  explicit Envelope(std::function<float(int)> of, int late = 0) : of_(std::move(of)), late_(late) {
    setLatencySamples(late);
  }
  void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override {
    auto next = midi.begin();
    for (int i = 0; i < audio.getNumSamples(); ++i) {
      for (; next != midi.end() && (*next).samplePosition <= i; ++next)
        if ((*next).getMessage().isNoteOn()) since_ = -late_;
      audio.setSample(0, i, 1.0f);
      audio.setSample(1, i, since_ < 0 ? 0.0f : of_(since_));
      if (since_ != kNever) ++since_;
    }
  }

 private:
  static constexpr int kNever = std::numeric_limits<int>::min();
  const std::function<float(int)> of_;
  const int late_;
  int since_ = kNever;
};

// Adds its parameter to each sample of what it hears, or of nothing.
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
    addParameter(new juce::AudioParameterFloat({"other", 1}, "Other",
                                               juce::NormalisableRange<float>(0.0f, 1.0f), 0.0f));
  }
  void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer&) override {
    for (int c = 0; c < 2; ++c)
      for (int i = 0; i < audio.getNumSamples(); ++i) audio.addSample(c, i, value->get());
  }

  juce::AudioParameterFloat* const value;
};

float Always(int) { return 1.0f; }
float Rises(int at) { return std::min(1.0f, static_cast<float>(at) / 4096); }

Curves Moved(float base, std::vector<Signal> signals) {
  return {.parameters = {{"value", {{0, base}}}}, .signals = std::move(signals)};
}
Signal ToValue(int from, float depth = 1.0f, int channel = 1) {
  return {from, channel, kParameter, "value", depth};
}

class ModulationTest : public testing::RackTest {
 protected:
  static std::vector<float> Play(Rack& of, int samples, int block = kBlock) {
    std::vector<float> left(static_cast<size_t>(samples)), right(left);
    for (int at = 0; at < samples; at += block) {
      float* const out[] = {left.data() + at, right.data() + at};
      of.Play(out, 2, std::min(block, samples - at), 0.0);
    }
    return left;
  }
};

TEST_F(ModulationTest, OneEnvelopeMovesPluginsOnSeveralTracks) {
  Envelope envelope(Rises);
  Knob one, two(2);
  Tone tone(0.0f);
  rack.SetChains({{1, {.signals = true}}, {3, {{{10}}}}});
  rack.SetCurves(2, Moved(0.25f, {ToValue(1, 0.5f)}));
  rack.SetCurves(10, Moved(0.0f, {ToValue(1, 0.25f)}));
  rack.Add(2, one);
  rack.Add(3, tone);
  rack.Add(10, two);
  rack.Add(1, envelope);  // Last, but it plays before what it moves.
  rack.SetNotes(1, {{kBeat, kBeat}});
  rack.PlaySong(0);
  const auto left = Play(rack, 2 * kBeatSamples);
  EXPECT_EQ(left[kBeatSamples], 0.25f);  // And nothing of the envelope itself.
  for (int i = 0; i < 4096; i += kStep)
    ASSERT_EQ(left[static_cast<size_t>(kBeatSamples + i)], 0.25f + 0.75f * Rises(i)) << i;
  EXPECT_EQ(left.back(), 1.0f);
}

TEST_F(ModulationTest, IsHeardAsKeysArePressedWhileTheSongStandsStill) {
  Envelope envelope(Rises);
  Knob knob;
  rack.SetChains({{1, {.signals = true}}});
  rack.SetCurves(2, Moved(0.5f, {ToValue(1, -0.5f)}));
  rack.Add(1, envelope);
  rack.Add(2, knob);
  Hear();
  EXPECT_EQ(heard[0].back(), 0.5f);
  Press(1);
  EXPECT_EQ(Settles()[0], 0.0f);
}

TEST_F(ModulationTest, SeveralAddUpAndStopAtTheEnds) {
  Envelope one(Always), two(Always);
  Knob knob;
  rack.SetChains({{1, {.signals = true}}, {2, {.signals = true}}});
  rack.Add(1, one);
  rack.Add(2, two);
  rack.Add(3, knob);
  Press(1);
  Press(2);
  for (const auto& [first, second, sum] :
       {std::tuple{0.25f, 0.125f, 0.625f}, {0.5f, 0.5f, 1.0f}, {-0.5f, -0.5f, 0.0f}}) {
    rack.SetCurves(3, Moved(0.25f, {ToValue(1, first), ToValue(2, second)}));
    EXPECT_EQ(Settles()[0], sum);
  }
  // From another output, and from one that it doesn't have.
  rack.SetCurves(3, Moved(0.0f, {ToValue(1, 0.5f, 0), ToValue(1, 0.25f, 2)}));
  EXPECT_EQ(Settles()[0], 0.5f);
}

TEST_F(ModulationTest, AddsToACurveOnItsSample) {
  Envelope envelope(Always);
  Knob knob;
  rack.SetChains({{1, {.signals = true}}});
  rack.SetCurves(2, {.parameters = {{"value", {{0, 0.0f}, {7, 0.0f}, {7, 0.5f}}}},
                     .signals = {ToValue(1, 0.25f)}});
  rack.Add(1, envelope);
  rack.Add(2, knob);
  Press(1);
  rack.PlaySong(0);
  const auto left = Play(rack, 640);
  EXPECT_EQ(left[0], 0.25f);
  EXPECT_EQ(left[174], 0.25f);
  EXPECT_EQ(left[175], 0.75f);
}

// From silence, and as far up as the fader goes.
TEST_F(ModulationTest, MovesVolumeAndPan) {
  constexpr float kRange = Mix::kLoudest - Mix::kQuietest;
  Envelope envelope(Always);
  Tone tone(0.5f);
  rack.SetChains({{1, {.signals = true}}, {2, {.out = {kBus}}}, {kBus, {.bus = true}}});
  rack.Add(1, envelope);
  rack.Add(2, tone);
  rack.SetMix(2, {.volume = Mix::kQuietest});
  Press(2);
  EXPECT_EQ(Settles()[0], 0.0f);
  rack.SetCurves(2, {.signals = {{1, 1, kVolume, {}, 60.0f / kRange}}});
  EXPECT_EQ(Settles()[0], 0.0f);
  Press(1);
  EXPECT_NEAR(Settles()[0], 0.5f, 1e-5f);
  rack.SetCurves(kBus, {.pan = {{0, 0.5f}}, .signals = {{1, 1, kPan, {}, -0.5f}}});
  EXPECT_NEAR(Settles()[0], 0.5f, 1e-5f);
  EXPECT_NEAR(Settles()[1], 0.125f, 1e-5f);
  rack.SetMix(2, {.volume = Mix::kQuietest, .mute = true});
  EXPECT_EQ(Settles()[0], 0.0f);
}

// A pluck would lose its attack in the time that a fader takes.
TEST_F(ModulationTest, AVolumeFollowsAnEnvelopeWithinAMillisecond) {
  Envelope envelope(Always);
  Tone tone(0.5f);
  rack.SetChains({{1, {.signals = true}}});
  rack.Add(1, envelope);
  rack.Add(2, tone);
  rack.SetMix(2, {.volume = Mix::kQuietest});
  rack.SetCurves(2, {.signals = {{1, 1, kVolume, {}, 60.0f / 66.0f}}});
  Press(2);
  Hear();
  Press(1);
  heard[0].clear();
  Hear();
  EXPECT_NEAR(heard[0][48], 0.5f, 1e-4f);
  EXPECT_LT(Jump(), 0.5f / 48 + 0.0001f);
  heard = {};
  rack.SetMix(2, {.volume = Mix::kQuietest, .mute = true});
  Hear(20);
  EXPECT_LT(Jump(), 0.5f / 480 + 0.0001f);  // That is one, though.
}

TEST_F(ModulationTest, IsHeardNowhereItself) {
  Envelope envelope(Always);
  rack.SetChains({{1, {.signals = true}}});
  rack.Add(1, envelope);
  Press(1);
  EXPECT_EQ(Settles()[0], 0.0f);
  EXPECT_EQ(board.PeakOf(1), 0.0f);
}

// The block, and where the song begins, change nothing. So an export is what was heard.
TEST_F(ModulationTest, IsTheSameInAnyBlocks) {
  const auto play = [](int most, int block) {
    Board other_board{};
    Rack other(other_board);
    other.Prepare(48000, most);
    Envelope envelope(Rises);
    Knob knob(2);
    Hum hum;
    other.SetChains({{1, {.signals = true}}, {2, {{{10}}}}});
    other.SetCurves(2, {.volume = {{0, 0.0f}, {kBeat, -6.0f}},
                        .signals = {{1, 1, kVolume, {}, -0.1f}, {1, 1, kPan, {}, 0.5f}}});
    other.SetCurves(10, {.parameters = {{"value", {{0, 0.0f}, {kBeat, 0.5f}}}},
                         .signals = {ToValue(1, 0.25f)}});
    other.Add(1, envelope);
    other.Add(2, hum);
    other.Add(10, knob);
    other.SetNotes(1, {{7, kBeat}, {301, kBeat, 62}});
    other.PlaySong(0);
    return Play(other, kBeatSamples, block);
  };
  const auto left = play(512, 512);
  EXPECT_GT(std::ranges::max(left), 0.3f);
  for (const auto& [most, block] : {std::pair{64, 64}, {512, 441}, {17, 400}}) {
    const auto other = play(most, block);
    for (size_t i = 0; i < left.size(); ++i) ASSERT_EQ(other[i], left[i]) << block << " " << i;
  }
}

// What a late plug-in makes of a note is moved by what the envelope made of the same one.
TEST_F(ModulationTest, IsAsLateAsWhatItMoves) {
  constexpr int kLate = 1000;
  Envelope envelope(Always), other(Always);
  Tone tone(0.0f);
  Effect late(1.0f, 0.0f, kLate);
  Knob before(2), after(2);
  rack.SetChains({{1, {.signals = true}}, {2, {{{10}, {11}, {12}}}}});
  rack.SetCurves(10, Moved(0.0f, {ToValue(1, 0.25f)}));
  rack.SetCurves(12, Moved(0.0f, {ToValue(1, 0.5f)}));
  rack.Add(1, envelope);
  rack.Add(2, tone);
  rack.Add(10, before);
  rack.Add(11, late);
  rack.Add(12, after);
  rack.SetNotes(1, {{8, kBeat}});  // Sample 200, so from 256 on.
  rack.PlaySong(0);
  const auto left = Play(rack, 3000);
  const auto first = std::ranges::find(left, 0.75f) - left.begin();
  EXPECT_NEAR(static_cast<double>(first), 256 + kLate, kStep);
  EXPECT_LE(std::ranges::count_if(left, [](float at) { return at != 0.0f && at != 0.75f; }), kStep);
}

TEST_F(ModulationTest, WhatItMovesWaitsForALateOne) {
  constexpr int kLate = 1000;
  Envelope envelope(Always, kLate);
  Tone tone(0.5f), plain(0.25f);
  rack.SetChains({{1, {.signals = true}}});
  rack.SetCurves(2, {.signals = {{1, 1, kVolume, {}, -1.0f}}});
  rack.Add(1, envelope);
  rack.Add(2, tone);
  rack.Add(3, plain);
  for (const int number : {1, 2, 3}) rack.SetNotes(number, {{0, kBeat}});
  rack.PlaySong(0);
  EXPECT_EQ(rack.latency().tracks, kLate);
  const auto left = Play(rack, 3000);
  EXPECT_EQ(left[kLate - 1], 0.0f);
  EXPECT_GT(left[kLate], 0.7f);
  EXPECT_EQ(left[kLate + 48], 0.25f);  // Only the plain one, a millisecond after it began.
  EXPECT_EQ(std::ranges::max(std::span(left).subspan(kLate + 48)), 0.25f);
}

TEST_F(ModulationTest, WaitsNoLongerThanItHasTo) {
  constexpr int kLate = 1000;
  Envelope envelope(Always, kLate);
  Tone tone(0.5f);
  Effect late(1.0f, 0.0f, kLate);
  Knob after(2);
  rack.SetChains({{1, {.signals = true}}, {2, {{{10}, {11}}}}});
  rack.SetCurves(2, {.signals = {{1, 1, kVolume, {}, -1.0f}}});
  rack.SetCurves(11, Moved(0.0f, {ToValue(1)}));
  rack.Add(1, envelope);
  rack.Add(2, tone);
  rack.Add(10, late);
  rack.Add(11, after);
  EXPECT_EQ(rack.latency().tracks, kLate);
}

TEST_F(ModulationTest, HasRoomToWaitAtAnotherRate) {
  constexpr int kLate = 60000;  // More than a second at first, and less after that.
  Envelope envelope(Always);
  Tone tone(0.0f);
  Effect late(1.0f);
  late.setLatencySamples(1000);
  Knob knob(2);
  rack.SetChains({{1, {.signals = true}}, {2, {{{10}, {11}}}}});
  rack.SetCurves(11, Moved(0.0f, {ToValue(1, 0.5f)}));
  rack.Add(1, envelope);
  rack.Add(2, tone);
  rack.Add(10, late);
  rack.Add(11, knob);
  Hear();
  late.setLatencySamples(kLate);
  rack.Prepare(96000, kBlock);
  Press(1);
  const auto left = Play(rack, kLate + 640);
  EXPECT_NEAR(static_cast<double>(std::ranges::find(left, 0.5f) - left.begin()), kLate, kStep);
}

TEST_F(ModulationTest, WithoutThePluginThatMovesItItIsWhereItWas) {
  Envelope envelope(Always);
  Knob knob;
  rack.SetChains({{1, {.signals = true}}});
  rack.SetCurves(2, Moved(0.25f, {ToValue(1, 0.5f)}));
  rack.Add(1, envelope);
  rack.Add(2, knob);
  Press(1);
  EXPECT_EQ(Settles()[0], 0.75f);
  While([&] { rack.TakeOut(1); });
  EXPECT_EQ(heard[0].back(), 0.25f);
  rack.Add(1, envelope);
  EXPECT_EQ(Settles()[0], 0.75f);
}

TEST_F(ModulationTest, OnceNothingMovesAKnobItGoesBackAndIsFree) {
  Envelope envelope(Always);
  Knob knob;
  rack.SetChains({{1, {.signals = true}}});
  rack.SetCurves(2, Moved(0.25f, {ToValue(1, 0.5f)}));
  rack.Add(1, envelope);
  rack.Add(2, knob);
  Press(1);
  EXPECT_EQ(Settles()[0], 0.75f);
  rack.SetCurves(2, {});
  rack.SetCurves(2, {.volume = {{0, 0.0f}}});  // Before the audio thread has seen that.
  EXPECT_EQ(Settles()[0], 0.25f);
  *knob.value = 0.5f;
  // Nor does it go back again as another does.
  rack.SetCurves(
      2, {.parameters = {{"other", {{0, 0.0f}}}}, .signals = {{1, 1, kParameter, "other", 1.0f}}});
  EXPECT_EQ(Settles()[0], 0.5f);
  rack.SetCurves(2, {});
  EXPECT_EQ(Settles()[0], 0.5f);
  EXPECT_EQ(knob.getParameters()[1]->getValue(), 0.0f);
  While([&] { rack.TakeOut(2); });
  *knob.value = 0.75f;
  rack.Add(2, knob);
  EXPECT_EQ(Settles()[0], 0.75f);
}

TEST_F(ModulationTest, IsWhereItShouldBeFromTheFirstSample) {
  Envelope envelope(Always);
  Knob knob;
  rack.SetChains({{1, {.signals = true}}});
  rack.SetCurves(2, {.parameters = {{"value", {{0, 0.0f}, {4 * kBeat, 1.0f}}}},
                     .signals = {ToValue(1, 0.25f)}});
  rack.Add(1, envelope);
  rack.Add(2, knob);
  Press(1);
  EXPECT_EQ(Settles()[0], 0.25f);
  rack.PlaySong(2 * kBeat + 1);  // Between two steps.
  EXPECT_NEAR(Play(rack, kBlock)[0], 0.75f, 0.01f);
}

TEST_F(ModulationTest, NeedsACurveToAddTo) {
  Envelope envelope(Always);
  Knob knob;
  *knob.value = 0.25f;
  rack.SetChains({{1, {.signals = true}}});
  rack.SetCurves(2, {.signals = {ToValue(1, 0.5f)}});
  rack.Add(1, envelope);
  rack.Add(2, knob);
  Press(1);
  EXPECT_EQ(Settles()[0], 0.25f);
}

// Nobody should make one, but it can't hang or crash either.
TEST_F(ModulationTest, NothingComesBackToWhereItHasBeen) {
  Knob one, two, three;
  rack.SetChains({{1, {.signals = true}}, {2, {.signals = true}}});
  rack.SetCurves(1, Moved(0.25f, {ToValue(2), ToValue(1)}));
  rack.SetCurves(2, Moved(0.25f, {ToValue(1)}));
  rack.SetCurves(3, Moved(0.0f, {ToValue(2, 0.5f)}));
  rack.Add(1, one);
  rack.Add(2, two);
  rack.Add(3, three);
  const float heard_now = Settles()[0];
  EXPECT_TRUE(heard_now == 0.25f || heard_now == 0.125f) << heard_now;
  EXPECT_EQ(Settles()[0], heard_now);
}

TEST_F(ModulationTest, OneThatGoesWrongMovesNothing) {
  Envelope envelope([](int at) {
    return at < 1000 ? std::numeric_limits<float>::quiet_NaN()
                     : std::numeric_limits<float>::infinity();
  });
  Knob knob;
  Tone tone(0.0f);
  rack.SetChains({{1, {.signals = true}}});
  rack.SetCurves(2, Moved(0.25f, {ToValue(1)}));
  rack.SetCurves(3, {.signals = {{1, 1, kVolume, {}, 1.0f}}});
  rack.Add(1, envelope);
  rack.Add(2, knob);
  rack.Add(3, tone);
  Press(1);
  Hear(5);
  EXPECT_EQ(heard[0].back(), 0.25f);
  EXPECT_EQ(Settles()[0], 0.25f);
}

TEST_F(ModulationTest, MovesTheEffectsOfTheMix) {
  Envelope envelope(Always);
  Knob knob(2);
  rack.SetChains({{1, {.signals = true}}, {kMix, {{{10}}}}});
  rack.SetCurves(10, Moved(0.0f, {ToValue(1, 0.5f)}));
  rack.Add(1, envelope);
  rack.Add(10, knob);
  Press(1);
  EXPECT_EQ(Settles()[0], 0.5f);
}

TEST_F(ModulationTest, NothingAllocatesAsItMoves) {
  rack.Prepare(48000, 512);
  Envelope envelope(Rises);
  Tone tone(0.5f);
  Effect late(1.0f, 0.0f, 100);
  Knob knob(2);
  rack.SetChains({{1, {.signals = true}}, {2, {{{10}, {11}}}}});
  rack.SetCurves(2, {.signals = {{1, 1, kVolume, {}, -0.1f}, {1, 1, kPan, {}, 0.1f}}});
  rack.SetCurves(11, Moved(0.0f, {ToValue(1, 0.5f)}));
  rack.Add(1, envelope);
  rack.Add(2, tone);
  rack.Add(10, late);
  rack.Add(11, knob);
  rack.SetTimeline({.loop = Loop{0, kBeat}});
  for (const int number : {1, 2}) rack.SetNotes(number, {{0, 100, 60}, {300, 100, 62}});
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
