// What plug-ins of a rack move of each other.

#include <gtest/gtest.h>

#include <algorithm>
#include <bitset>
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

// Plays 1 on both as long as a key is down. Like many, it knows no message to end them all.
class Gate final : public testing::Instrument {
 public:
  void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override {
    for (const auto each : midi) {
      const auto message = each.getMessage();
      if (message.isNoteOnOrOff()) down_.set(message.getNoteNumber(), message.isNoteOn());
    }
    for (int c = 0; c < 2; ++c)
      for (int i = 0; i < audio.getNumSamples(); ++i)
        audio.setSample(c, i, down_.any() ? 1.0f : 0.0f);
  }

 private:
  std::bitset<128> down_;
};

// Knows where the pedal is, and has one channel to hear besides one that is always at 1.
class Pedal final : public testing::Instrument {
 public:
  Pedal()
      : Instrument(BusesProperties()
                       .withOutput("Out", juce::AudioChannelSet::mono())
                       .withOutput("Envelope", juce::AudioChannelSet::mono())) {}
  void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override {
    for (const auto each : midi)
      if (const auto message = each.getMessage(); message.isSustainPedalOn())
        down = true;
      else if (message.isSustainPedalOff())
        down = false;
    for (int c = 0; c < 2; ++c)
      juce::FloatVectorOperations::fill(audio.getWritePointer(c), c == 0 ? 0.25f : 1.0f,
                                        audio.getNumSamples());
  }

  bool down = false;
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

// Whether its sidechain has any sound.
class Listens final : public testing::Instrument {
 public:
  Listens()
      : Instrument(BusesProperties()
                       .withInput("In", juce::AudioChannelSet::stereo())
                       .withInput("Side", juce::AudioChannelSet::stereo())
                       .withOutput("Out", juce::AudioChannelSet::stereo())) {}
  void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer&) override {
    heard = audio.getMagnitude(2, 0, audio.getNumSamples()) > 0.0f;
  }

  bool heard = false;
};

float Always(int) { return 1.0f; }
float Pulse(int at) { return at < 4096 ? 1.0f : 0.0f; }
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
  for (int i = 0; i < 4096; ++i)  // Not on each sample, as the plug-ins play in parts for it.
    ASSERT_EQ(left[static_cast<size_t>(kBeatSamples + i)], 0.25f + 0.75f * Rises(i / kStep * kStep))
        << i;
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

// As the synth that it shapes is the one that is played. The keys are still that one's alone to
// record.
TEST_F(ModulationTest, HasTheKeysOfThoseThatItFollows) {
  Envelope envelope(Always);
  Tone tone(0.5f), other(0.25f);
  rack.SetChains({{1, {.signals = true, .follows = {2}}}});
  rack.SetCurves(2, {.signals = {{1, 1, kVolume, {}, -1.0f}}});
  rack.Add(1, envelope);
  rack.Add(2, tone);
  rack.Add(3, other);
  Press(3);
  EXPECT_EQ(Settles()[0], 0.25f);
  rack.PlaySong(0);
  Hear();
  Press(2);
  EXPECT_EQ(Settles()[0], 0.25f);  // Which it silences.
  std::vector<int> played;
  board.played.Take([&](const Played& each) { played.push_back(each.plugin); });
  EXPECT_EQ(played, std::vector{2});
}

// As it never hears of the end of it.
TEST_F(ModulationTest, LetsGoOfAKeyOnceItNoLongerFollows) {
  Gate gate;
  Tone tone(0.5f);
  rack.SetCurves(2, {.signals = {{1, 0, kVolume, {}, -1.0f}}});
  rack.SetChains({{1, {.signals = true, .follows = {2, 3}}}});
  rack.Add(1, gate);
  rack.Add(2, tone);
  Press(2);
  EXPECT_EQ(Settles()[0], 0.0f);
  rack.SetChains({{1, {.signals = true, .follows = {2}}}, {2, {}}});
  Press(2);
  EXPECT_EQ(Settles()[0], 0.0f);
  rack.SetChains({{1, {.signals = true, .follows = {2, 3}}}});  // One more cuts nothing.
  EXPECT_EQ(Settles()[0], 0.0f);
  rack.SetChains({{1, {.signals = true}}});
  EXPECT_EQ(Settles()[0], 0.5f);
}

TEST_F(ModulationTest, ItsOwnNoteGoesOnOnceItNoLongerFollowsAnother) {
  Gate gate;
  Tone tone(0.5f);
  rack.SetCurves(2, {.signals = {{1, 0, kVolume, {}, -1.0f}}});
  rack.SetChains({{1, {.signals = true, .follows = {3}}}});
  rack.Add(1, gate);
  rack.Add(2, tone);
  rack.SetNotes(1, {{0, kBeat}});
  rack.PlaySong(0);
  Press(2);
  EXPECT_EQ(Settles()[0], 0.0f);
  rack.SetChains({{1, {.signals = true}}});
  EXPECT_EQ(Settles()[0], 0.0f);
  Hear(200);  // And ends as it would have.
  EXPECT_EQ(Settles()[0], 0.5f);
}

// Or one that counts them would hold it for good.
TEST_F(ModulationTest, ANoteThatBeginsAgainHasEndedFirst) {
  class Counts final : public testing::Instrument {
   public:
    void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override {
      for (const auto event : midi) {
        down += event.getMessage().isNoteOn() - event.getMessage().isNoteOff();
        begun += event.getMessage().isNoteOn();
        most = std::max(most, down);
      }
      audio.clear();
    }
    int down = 0, begun = 0, most = 0;
  } counts;
  rack.SetChains({{1, {.signals = true, .follows = {3}}}});
  rack.Add(1, counts);
  rack.SetNotes(1, {{0, kBeat}});
  rack.PlaySong(0);
  Hear(10);
  rack.SetChains({{1, {.signals = true}}});
  Hear(10);
  EXPECT_EQ(counts.begun, 2);
  EXPECT_EQ(counts.most, 1);
}

TEST_F(ModulationTest, LetsGoOfTheNotesOfWhatItNoLongerFollows) {
  Gate gate;
  Tone tone(0.5f);
  rack.SetCurves(2, {.signals = {{1, 0, kVolume, {}, -1.0f}}});
  rack.Add(1, gate);
  rack.Add(2, tone);
  rack.PlaySong(0);
  Press(2);
  // The notes come before the next block or after it.
  for (const int blocks : {0, 1}) {
    rack.SetChains({{1, {.signals = true, .follows = {3}}}});
    rack.SetNotes(1, {{0, 8 * kBeat}});
    rack.PlaySong(0);
    EXPECT_EQ(Settles()[0], 0.0f) << blocks;
    rack.SetChains({{1, {.signals = true}}});
    Hear(blocks);
    rack.SetNotes(1, {});
    EXPECT_EQ(Settles()[0], 0.5f) << blocks;
  }
}

TEST_F(ModulationTest, LetsGoOfWhatHoldsTheKeysToo) {
  Pedal mover;
  Tone tone(0.5f);
  rack.SetChains({{1, {.signals = true, .follows = {2}}}});
  rack.Add(1, mover);
  rack.Add(2, tone);
  rack.Send(2, juce::MidiMessage::controllerEvent(1, 64, 127));
  Hear();
  ASSERT_TRUE(mover.down);
  rack.SetChains({{1, {.signals = true}}});
  Hear();
  EXPECT_FALSE(mover.down);
}

// As when its outputs are turned on.
TEST_F(ModulationTest, TakenOutAndBackItGoesOnWithItsNote) {
  Gate gate;
  Tone tone(0.5f);
  rack.SetCurves(2, {.signals = {{1, 0, kVolume, {}, -1.0f}}});
  rack.SetChains({{1, {.signals = true}}});
  rack.Add(1, gate);
  rack.Add(2, tone);
  rack.SetNotes(1, {{0, 8 * kBeat}});
  Press(2);
  rack.PlaySong(0);
  EXPECT_EQ(Settles()[0], 0.0f);
  rack.TakeOut(1);
  Gate fresh;
  rack.Add(1, fresh);
  EXPECT_EQ(Settles()[0], 0.0f);
}

// Its other outputs are no side of it.
TEST_F(ModulationTest, OnlyItsMainOutputIsHeard) {
  Pedal mono;
  rack.Add(1, mono);
  Hear();
  EXPECT_EQ(heard[0].back(), 0.25f);
  EXPECT_EQ(heard[1].back(), 0.25f);
}

TEST_F(ModulationTest, MovesTheVolumeOfTheMixInTimeWithItsSound) {
  Envelope envelope(Always);
  Tone tone(0.5f);
  Effect late(1.0f, 0.0f, 1000);
  rack.SetChains({{1, {.signals = true}}, {kMix, {{{10}}}}});
  rack.SetCurves(kMix, {.signals = {{1, 1, kVolume, {}, -1.0f}}});
  rack.Add(1, envelope);
  rack.Add(2, tone);
  rack.Add(10, late);
  Press(2);
  Hear(100);
  EXPECT_EQ(heard[0].back(), 0.5f);
  heard = {};
  Press(1);
  Hear(100);
  EXPECT_EQ(heard[0][999], 0.5f);
  EXPECT_LT(heard[0][1000], 0.5f);
  EXPECT_EQ(heard[0].back(), 0.0f);
}

// A send goes with the volume that is moved, and its own curve is on top.
TEST_F(ModulationTest, ASendWithACurveFollowsAVolumeThatIsMoved) {
  Envelope envelope(Always);
  Tone tone(0.5f);
  rack.SetChains({{1, {.signals = true}},
                  {2, {.out = {kMix, 0.0f}, .sends = {{kBus, 1.0f, {{0, -20.0f}}}}}},
                  {kBus, {.bus = true}}});
  rack.SetCurves(2, {.signals = {{1, 1, kVolume, {}, -20.0f / 66}}});
  rack.Add(1, envelope);
  rack.Add(2, tone);
  Press(2);
  EXPECT_NEAR(Settles()[0], 0.05f, 1e-5f);
  Press(1);
  EXPECT_NEAR(Settles()[0], 0.005f, 1e-5f);
}

// Where a pluck would lose its attack.
TEST_F(ModulationTest, ASendWithACurveIsAsQuickThoughThatOfAnotherChanges) {
  Envelope envelope(Always);
  Tone tone(0.5f);
  Chains chains{{1, {.signals = true}},
                {2, {.out = {kMix, 0.0f}, .sends = {{kBus, 1.0f, {{0, 0.0f}}}}}},
                {kBus, {.bus = true}}};
  rack.SetChains(chains);
  rack.SetCurves(2, {.signals = {{1, 1, kVolume, {}, -1.0f}}});
  rack.Add(1, envelope);
  rack.Add(2, tone);
  Press(2);
  Hear(100);
  heard = {};
  chains[3].sends = {{kBus, 1.0f, {{0, -6.0f}}}};
  rack.SetChains(chains);
  Press(1);
  Hear(100);
  EXPECT_LT(heard[0][100], 0.01f);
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
  // And no further than either goes.
  rack.SetCurves(kBus, {.pan = {{0, 0.5f}}, .signals = {{1, 1, kPan, {}, 1.0f}}});
  EXPECT_EQ(Settles()[0], 0.0f);
  EXPECT_NEAR(Settles()[1], 0.25f, 1e-5f);
  rack.SetCurves(kBus, {});
  rack.SetCurves(2, {.signals = {{1, 1, kVolume, {}, 1.0f}, {1, 0, kVolume, {}, 1.0f}}});
  EXPECT_NEAR(Settles()[0], 0.5f * std::pow(10.0f, 6.0f / 20), 1e-5f);
  rack.SetMix(2, {.volume = Mix::kQuietest, .mute = true});
  EXPECT_EQ(Settles()[0], 0.0f);
}

TEST_F(ModulationTest, AVolumeStaysWhereTheSongStopped) {
  Envelope envelope([](int) { return 0.0f; });
  Tone tone(0.5f);
  rack.SetChains({{1, {.signals = true}}});
  rack.SetCurves(2,
                 {.volume = {{0, 0.0f}, {kBeat, -40.0f}}, .signals = {{1, 1, kVolume, {}, 1.0f}}});
  rack.Add(1, envelope);
  rack.Add(2, tone);
  Press(2);
  rack.PlaySong(0);
  const float last = Play(rack, kBeatSamples / 2).back();
  EXPECT_NEAR(last, 0.05f, 0.001f);
  rack.StopSong();
  EXPECT_NEAR(Settles()[0], last, 0.001f);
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

// Only the envelope is quick, not what is done by hand.
TEST_F(ModulationTest, AnUnmuteAndAFaderAreAsGentleAsWithoutAnEnvelope) {
  bool up = true;
  Envelope envelope([&](int) { return up ? 1.0f : 0.0f; });
  Tone tone(0.5f);
  rack.SetChains({{1, {.signals = true}}});
  rack.Add(1, envelope);
  rack.Add(2, tone);
  rack.SetCurves(2, {.signals = {{1, 1, kVolume, {}, -6.0f / 66.0f}}});
  Press(1);
  Press(2);
  Hear(100);
  const auto is_gentle = [&](const char* what) {
    heard = {};
    Hear(20);
    EXPECT_GT(Jump(), 0.0f) << what;
    EXPECT_LT(Jump(), 0.5f / 480 + 0.0001f) << what;
  };
  rack.SetMix(2, {.mute = true});
  is_gentle("mute");
  rack.SetMix(2, {});
  is_gentle("unmute");
  rack.SetMix(2, {.volume = -30.0});
  is_gentle("volume");
  rack.SetMix(2, {.pan = 1.0});
  is_gentle("pan");
  rack.SetMix(2, {});  // Which is only the left.
  is_gentle("centre");
  rack.SetChains({{1, {.signals = true}}, {2, {.silent = true}}});
  is_gentle("silent");
  rack.SetChains({{1, {.signals = true}}});
  is_gentle("heard");
  rack.SetCurves(2, {.volume = {{0, 0.0f}}, .signals = {{1, 1, kVolume, {}, -60.0f / 66.0f}}});
  is_gentle("signal");
  up = false;  // And after that it is quick again.
  heard = {};
  Hear(20);
  EXPECT_GT(Jump(), 0.5f / 100);
  up = true;
  Hear(20);
  rack.Remove(1);
  is_gentle("gone");
}

// As it is on any other track.
TEST_F(ModulationTest, AStepInACurveIsAsGentleWithAnEnvelope) {
  Envelope envelope(Always);
  Tone tone(0.5f);
  rack.SetChains({{1, {.signals = true}}});
  rack.Add(1, envelope);
  rack.Add(2, tone);
  Press(1);
  Press(2);
  for (const bool pans : {false, true}) {
    const Curve steps = pans ? Curve{{0, 0.0f}, {kBeat, 0.0f}, {kBeat, 1.0f}}
                             : Curve{{0, 0.0f}, {kBeat, 0.0f}, {kBeat, -40.0f}};
    Curves curves{.signals = {{1, 1, pans ? kPan : kVolume, {}, 0.01f}}};
    (pans ? curves.pan : curves.volume) = steps;
    rack.SetCurves(2, curves);
    rack.PlaySong(0);
    Hear(50);
    heard = {};
    Hear(2 * kBeatSamples / kBlock);
    EXPECT_GT(Jump(), 0.0f) << pans;
    EXPECT_LT(Jump(), 0.5f / 480 + 0.0001f) << pans;
  }
}

TEST_F(ModulationTest, AStepInTheCurveOfASendIsAsGentleWithAnEnvelope) {
  Envelope envelope(Always);
  Tone tone(0.5f);
  rack.SetChains({{1, {.signals = true}},
                  {2,
                   {.out = {kMix, 0.0f},
                    .sends = {{kBus, 1.0f, {{0, 0.0f}, {kBeat, 0.0f}, {kBeat, -40.0f}}}}}},
                  {kBus, {.bus = true}}});
  rack.Add(1, envelope);
  rack.Add(2, tone);
  rack.SetCurves(2, {.signals = {{1, 1, kVolume, {}, 0.01f}}});
  Press(1);
  Press(2);
  rack.PlaySong(0);
  Hear(50);
  heard = {};
  Hear(2 * kBeatSamples / kBlock);
  EXPECT_LT(heard[0].back(), 0.01f);
  EXPECT_LT(Jump(), 0.55f / 480 + 0.0001f);
}

// However far it goes in a block.
TEST_F(ModulationTest, IsAsQuickWhileACurveRamps) {
  Envelope envelope(Always);
  Tone tone(0.5f);
  rack.SetChains({{1, {.signals = true}}});
  rack.Add(1, envelope);
  rack.Add(2, tone);
  rack.SetCurves(2,
                 {.volume = {{0, 0.0f}, {kBeat, -20.0f}}, .signals = {{1, 1, kVolume, {}, -1.0f}}});
  Press(2);
  rack.PlaySong(0);
  Hear(100);
  heard = {};
  Press(1);
  Hear(2);
  EXPECT_EQ(heard[0][64], 0.0f);
}

// Even if it moves so fast that a fader would never catch up with it.
TEST_F(ModulationTest, IsQuickAgainOnceWhatWasDoneByHandIsOver) {
  // It turns shortly before a block ends, so that the gain is halfway as the next one begins.
  Envelope envelope([](int at) { return (at + 12) / kBlock % 2 == 0 ? 0.0f : 1.0f; });
  Tone tone(0.5f);
  rack.SetChains({{1, {.signals = true}}});
  rack.Add(1, envelope);
  rack.Add(2, tone);
  rack.SetCurves(2, {.signals = {{1, 1, kVolume, {}, -6.0f / 66.0f}}});
  Press(1);
  Press(2);
  Hear(100);
  rack.SetMix(2, {.volume = -0.1});
  Hear(20);
  heard = {};
  Hear(10);
  EXPECT_NEAR(std::ranges::max(heard[0]), 0.494f, 0.001f);
  EXPECT_NEAR(std::ranges::min(heard[0]), 0.248f, 0.001f);
}

TEST_F(ModulationTest, APanFollowsAsQuickly) {
  Envelope envelope(Always);
  Tone tone(0.5f);
  rack.SetChains({{1, {.signals = true}}});
  rack.Add(1, envelope);
  rack.Add(2, tone);
  rack.SetCurves(2, {.signals = {{1, 1, kPan, {}, 1.0f}}});
  Press(2);
  Hear();
  Press(1);
  heard[0].clear();
  Hear();
  EXPECT_GT(heard[0][40], 0.0f);
  EXPECT_NEAR(heard[0][48], 0.0f, 1e-4f);
}

// But a sidechain may listen, to duck by its shape.
TEST_F(ModulationTest, IsHeardNowhereItself) {
  Envelope envelope(Always);
  rack.SetChains({{1, {.sends = {{kBus}}, .signals = true}}, {kBus, {.bus = true}}});
  rack.Add(1, envelope);
  Press(1);
  EXPECT_EQ(Settles()[0], 0.0f);
  EXPECT_EQ(board.PeakOf(1), 0.0f);
  Tone tone(0.0f);
  Listens listens;
  rack.SetChains({{1, {.signals = true}}, {2, {{{10, true, 1}}}}});
  rack.Add(2, tone);
  rack.Add(10, listens);
  EXPECT_EQ(Settles()[0], 0.0f);
  EXPECT_TRUE(listens.heard);
}

// The block, and where the song begins, change nothing. So an export is what was heard.
TEST_F(ModulationTest, IsTheSameInAnyBlocksFromAnywhere) {
  constexpr Tick kFrom = 7;
  constexpr int kBefore = 175;  // Samples.
  const auto play = [](int most, int block, Tick from = 0) {
    Board other_board{};
    Rack other(other_board);
    other.Prepare(48000, most);
    Envelope envelope(Rises);
    Knob knob(2);
    Tone tone(0.25f);
    other.SetChains({{1, {.signals = true}}, {2, {{{10}}}}});
    other.SetCurves(2, {.volume = {{0, 0.0f}, {kBeat, -6.0f}},
                        .signals = {{1, 1, kVolume, {}, -0.1f}, {1, 1, kPan, {}, 0.5f}}});
    other.SetCurves(10, {.parameters = {{"value", {{0, 0.0f}, {kBeat, 0.5f}}}},
                         .signals = {ToValue(1, 0.25f)}});
    other.Add(1, envelope);
    other.Add(2, tone);
    other.Send(2, juce::MidiMessage::noteOn(1, 60, juce::uint8{100}));
    other.Add(10, knob);
    other.SetNotes(1, {{17, kBeat}, {301, kBeat, 62}});
    other.PlaySong(static_cast<double>(from));
    return Play(other, kBeatSamples, block);
  };
  const auto left = play(512, 512);
  EXPECT_GT(std::ranges::max(left), 0.3f);
  for (const auto& [most, block] : {std::pair{64, 64}, {512, 441}, {17, 400}}) {
    const auto other = play(most, block);
    for (size_t i = 0; i < left.size(); ++i) ASSERT_EQ(other[i], left[i]) << block << " " << i;
  }
  const auto some = play(512, 512, kFrom);
  for (size_t i = 0; i + kBefore < left.size(); ++i) ASSERT_EQ(some[i], left[i + kBefore]) << i;
}

TEST_F(ModulationTest, AVolumeAndAPanAreAsLateAsTheirSound) {
  constexpr int kLate = 1000;
  Envelope envelope(Pulse);
  Tone tone(0.5f);
  Effect late(1.0f, 0.0f, kLate);
  rack.SetChains({{1, {.signals = true}}, {2, {{{10}}}}});
  rack.Add(1, envelope);
  rack.Add(2, tone);
  rack.Add(10, late);
  rack.SetNotes(1, {{kBeat, kBeat}});
  Press(2);
  Hear(100);
  for (const auto to : {kVolume, kPan}) {
    rack.SetCurves(2, {.signals = {{1, 1, to, {}, to == kPan ? 1.0f : -1.0f}}});
    rack.StopSong();
    Hear(100);
    rack.PlaySong(0);
    const auto left = Play(rack, 2 * kBeatSamples);
    EXPECT_EQ(left[kBeatSamples + kLate - 1], 0.5f);
    EXPECT_LT(left[kBeatSamples + kLate], 0.5f);
    EXPECT_EQ(left[kBeatSamples + kLate + 48], 0.0f);
  }
}

TEST_F(ModulationTest, EachWayOutChangesTheSoundOfItsPlace) {
  constexpr int kLate = 1000;
  Envelope envelope(Always);
  Tone tone(0.5f), other(0.0f);
  Effect late(1.0f, 0.0f, kLate);
  rack.SetChains({{1, {.signals = true}},
                  {2, {.sends = {{kBus}}}},
                  {3, {.links = {{10}}, .out = {kBus}}},
                  {kBus, {.bus = true}},
                  {kMix, {}}});
  rack.SetCurves(2, {.signals = {{1, 1, kVolume, {}, -1.0f}}});
  rack.Add(1, envelope);
  rack.Add(2, tone);
  rack.Add(3, other);
  rack.Add(10, late);
  rack.SetNotes(1, {{kBeat, kBeat}});
  Press(2);
  rack.PlaySong(0);
  const auto left = Play(rack, 2 * kBeatSamples);
  EXPECT_EQ(left[kBeatSamples + kLate - 1], 1.0f);
  EXPECT_LT(left[kBeatSamples + kLate], 1.0f);
  EXPECT_EQ(left.back(), 0.0f);
}

// Which has another place among them all once one more track goes there.
TEST_F(ModulationTest, StaysInTimeAsAnotherTrackComesToItsBus) {
  const auto play = [](bool comes) {
    Board other_board{};
    Rack other(other_board);
    other.Prepare(48000, kBlock);
    Envelope envelope(Rises);
    Tone tone(0.5f), silence(0.0f);
    Effect late(1.0f, 0.0f, 1000);
    other.SetChains({{1, {.signals = true}},
                     {2, {.links = {{10}}, .out = {kBus}}},
                     {3, {.out = {kBus}}},
                     {kBus, {.bus = true}}});
    other.SetCurves(2, {.signals = {{1, 1, kVolume, {}, -0.5f}}});
    other.Add(1, envelope);
    other.Add(2, tone);
    other.Add(10, late);
    for (const int number : {1, 2})
      other.Send(number, juce::MidiMessage::noteOn(1, 60, juce::uint8{100}));
    auto left = Play(other, 2048);
    if (comes) other.Add(3, silence);
    const auto rest = Play(other, 4096);
    left.insert(left.end(), rest.begin(), rest.end());
    return left;
  };
  const auto with = play(true), without = play(false);
  for (size_t i = 0; i < with.size(); ++i) ASSERT_EQ(with[i], without[i]) << i;
}

TEST_F(ModulationTest, TwoFromOneOutputAddUpHoweverLate) {
  const auto play = [](std::vector<Signal> signals) {
    Board other_board{};
    Rack other(other_board);
    other.Prepare(48000, 512);
    Envelope envelope(Rises);
    Tone silence(0.0f);
    Effect late(1.0f, 0.0f, 1000);
    Knob knob(2);
    other.SetChains({{1, {.signals = true}}, {2, {{{10}, {11}}}}});
    other.SetCurves(11, Moved(0.0f, std::move(signals)));
    other.Add(1, envelope);
    other.Add(2, silence);
    other.Add(10, late);
    other.Add(11, knob);
    other.Send(1, juce::MidiMessage::noteOn(1, 60, juce::uint8{100}));
    return Play(other, 6000, 512);
  };
  const auto two = play({ToValue(1, 0.25f), ToValue(1, 0.25f)}), one = play({ToValue(1, 0.5f)});
  EXPECT_EQ(one.back(), 0.5f);
  for (size_t i = 0; i < one.size(); ++i) ASSERT_EQ(two[i], one[i]) << i;
}

// Of the sound that comes to a late plug-in, which goes round later than the song does.
TEST_F(ModulationTest, IsInPlaceAsSoonAsTheLoopGoesRound) {
  constexpr int kLate = 1000, kStart = 25;  // A tick is that many samples.
  Envelope envelope([](int) { return 0.0f; });
  Tone tone(0.0f);
  Effect late(1.0f, 0.0f, kLate);
  Knob knob(2);
  rack.SetChains({{1, {.signals = true}}, {2, {{{10}, {11}}}}});
  rack.SetCurves(11, {.parameters = {{"value", {{0, 0.0f}, {kBeat / 2, 0.0f}, {kBeat / 2, 1.0f}}}},
                      .signals = {ToValue(1)}});
  rack.Add(1, envelope);
  rack.Add(2, tone);
  rack.Add(10, late);
  rack.Add(11, knob);
  rack.SetTimeline({.loop = Loop{1, kBeat}});
  rack.PlaySong(1);
  const auto left = Play(rack, 2 * kBeatSamples);
  const auto round = static_cast<size_t>(kBeatSamples - kStart + kLate);
  EXPECT_EQ(left[round - 1], 1.0f);
  EXPECT_EQ(left[round], 0.0f);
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
  rack.SetCurves(2, {.signals = {{1, 1, kPan, {}, 1.0f}}});
  EXPECT_EQ(rack.latency().tracks, kLate);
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

// And nothing of what it played before.
TEST_F(ModulationTest, HasRoomToWaitAtAnotherRate) {
  constexpr int kLate = 60000;  // More than a second at first, and less after that.
  Envelope envelope(Pulse);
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
  Press(1);
  Hear(100);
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

TEST_F(ModulationTest, AKnobGoesBackEvenIfItsCurveGoesFirst) {
  Envelope envelope(Always);
  Knob knob;
  rack.SetChains({{1, {.signals = true}}});
  rack.SetCurves(2, Moved(0.25f, {ToValue(1, 0.5f)}));
  rack.Add(1, envelope);
  rack.Add(2, knob);
  Press(1);
  EXPECT_EQ(Settles()[0], 0.75f);
  rack.SetCurves(2, Moved(0.5f, {ToValue(1, 0.5f)}));
  EXPECT_EQ(Settles()[0], 1.0f);
  rack.SetCurves(2, Moved(0.125f, {ToValue(1, 0.5f)}));  // Where it goes is the last of these.
  EXPECT_EQ(Settles()[0], 0.625f);
  rack.SetCurves(2, {.signals = {ToValue(1, 0.5f)}});
  EXPECT_EQ(Settles()[0], 0.125f);
}

// Or the two would change places again and again.
TEST_F(ModulationTest, OneThatNoLongerMovesOthersMayHearThem) {
  Envelope envelope(Always);
  Tone tone(0.5f);
  Listens listens;
  rack.SetChains({{1, {.links = {{10, true, 2}}}}, {2, {}}});
  rack.SetCurves(2, {.signals = {{1, 1, kVolume, {}, -0.1f}}});
  rack.Add(1, envelope);
  rack.Add(2, tone);
  rack.Add(10, listens);
  Press(2);
  const float now = Settles()[0];
  EXPECT_TRUE(listens.heard);
  for (int i = 0; i < 4; ++i) {
    rack.SetMix(3, {.volume = -1.0 * i});
    EXPECT_EQ(Settles()[0], now);
    EXPECT_TRUE(listens.heard);
  }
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

// More than any one plug-in can be, as the tracks and the mix each are.
TEST_F(ModulationTest, IsAsLateAsTheMix) {
  constexpr int kLate = 40000;
  Envelope envelope(Always);
  Tone tone(0.0f);
  Effect late(1.0f), later(1.0f);
  late.setLatencySamples(kLate);
  later.setLatencySamples(kLate);
  Knob knob(2);
  rack.SetChains({{1, {.signals = true}}, {2, {{{10}}}}, {kMix, {{{11}, {12}}}}});
  rack.SetCurves(12, Moved(0.0f, {ToValue(1, 0.5f)}));
  rack.Add(1, envelope);
  rack.Add(2, tone);
  rack.Add(10, late);
  rack.Add(11, later);
  rack.Add(12, knob);
  Press(1);
  const auto left = Play(rack, 2 * kLate + 640);
  EXPECT_NEAR(static_cast<double>(std::ranges::find(left, 0.5f) - left.begin()), 2 * kLate, kStep);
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
