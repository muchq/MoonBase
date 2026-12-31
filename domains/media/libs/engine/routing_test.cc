// What a rack does with buses, sends and sidechains.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <memory>
#include <thread>
#include <vector>

#include "domains/media/libs/audio/testing/allocations.h"
#include "domains/media/libs/engine/rack.h"
#include "domains/media/libs/engine/testing/instrument.h"
#include "domains/media/libs/engine/testing/rack_test.h"

namespace engine {
namespace {

using testing::Effect;
using testing::Hum;
using testing::kBlock;
using testing::kHalf;
using testing::Sides;
using testing::Tone;

constexpr int kBus = -20, kOther = -21;

// Takes what its sidechain hears away from what goes through it, late.
class Minus final : public testing::Instrument {
 public:
  explicit Minus(int late = 0, const juce::AudioChannelSet& side = juce::AudioChannelSet::stereo())
      : Instrument(BusesProperties()
                       .withInput("In", juce::AudioChannelSet::stereo())
                       .withInput("Sidechain", side)
                       .withOutput("Out", juce::AudioChannelSet::stereo())),
        late_(late) {
    setLatencySamples(late);
  }
  void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer&) override {
    for (int i = 0; i < audio.getNumSamples(); ++i, ++at_)
      for (int c = 0; c < 2; ++c) {
        auto& kept = kept_[static_cast<size_t>(c)];
        kept[at_ % kept.size()] =
            audio.getSample(c, i) - audio.getSample(std::min(c + 2, audio.getNumChannels() - 1), i);
        audio.setSample(c, i, kept[(at_ + kept.size() - late_) % kept.size()]);
      }
  }

 private:
  const size_t late_;
  std::array<std::array<float, 4096>, 2> kept_{};
  size_t at_ = 0;
};

class RoutingTest : public testing::RackTest {};

TEST_F(RoutingTest, ASidechainHearsWhatIsBeforeAMovingVolumeToo) {
  Tone one(0.5f), two(0.25f);
  Minus minus;
  rack.SetChains({{2, {{{10, true, 1}}}}});
  rack.SetCurves(1, {.volume = {{0, Mix::kQuietest}}});
  rack.Add(1, one);
  rack.Add(2, two);
  rack.Add(10, minus);
  for (const int track : {1, 2}) Press(track);
  EXPECT_EQ(Settles()[0], -0.25f);
}

TEST_F(RoutingTest, WhatGoesIntoABusGoesThroughItsEffectsAndItsVolume) {
  Tone one(0.25f), two(0.125f), three(0.5f);
  Effect plus(1.0f, 0.125f);
  rack.SetMix(kBus, {.volume = kHalf});
  rack.SetChains({{1, {.out = {kBus}}}, {2, {.out = {kBus}}}, {kBus, {{{10}}, false, true}}});
  rack.Add(1, one);
  rack.Add(2, two);
  rack.Add(3, three);
  rack.Add(10, plus);
  for (const int track : {1, 2, 3}) Press(track);
  EXPECT_NEAR(Settles()[0], 0.5f + 0.5f / 2, 1e-6f);
  EXPECT_NEAR(heard[1].back(), 0.25f + 0.3125f / 2, 1e-6f);
  board.PeakOf(kBus) = 0.0f;
  Hear();
  EXPECT_NEAR(board.PeakOf(kBus), 0.25f, 1e-6f);
  EXPECT_NEAR(board.PeakOf(1), 0.25f, 1e-6f);
  rack.SetMix(kBus, {.mute = true});
  EXPECT_NEAR(Settles()[0], 0.5f, 1e-6f);
}

TEST_F(RoutingTest, ASendAddsToWhatGoesOutAndFollowsTheVolume) {
  Tone tone(0.25f);
  Effect twice(2.0f);
  rack.SetChains({{1, {.sends = {{kBus, 0.5f}}}}, {kBus, {{{10}}, false, true}}});
  rack.Add(1, tone);
  rack.Add(10, twice);
  Press(1);
  EXPECT_NEAR(Settles()[0], 0.25f + 0.25f, 1e-6f);
  rack.SetMix(1, {.volume = kHalf});
  EXPECT_NEAR(Settles()[0], 0.25f, 1e-6f);
  rack.SetMix(1, {.mute = true});
  EXPECT_EQ(Settles()[0], 0.0f);
}

TEST_F(RoutingTest, OnlyTheSendCanBeHeard) {
  Tone tone(0.25f);
  rack.SetChains({{1, {.out = {kMix, 0.0f}, .sends = {{kBus, 0.5f}}}}, {kBus, {.bus = true}}});
  rack.Add(1, tone);
  Press(1);
  EXPECT_NEAR(Settles()[0], 0.125f, 1e-6f);
}

// Whichever comes first by number.
TEST_F(RoutingTest, BusesGoIntoBuses) {
  Tone tone(0.25f);
  Effect twice(2.0f), plus(1.0f, 0.125f);
  for (const auto& [inner, outer] : {std::pair{kBus, kOther}, std::pair{kOther, kBus}}) {
    Rack nested(board);
    nested.Prepare(48000, kBlock);
    nested.SetChains({{1, {.out = {inner}}},
                      {inner, {{{10}}, false, true, {outer}}},
                      {outer, {{{11}}, false, true}}});
    nested.Add(1, tone);
    nested.Add(10, twice);
    nested.Add(11, plus);
    nested.Send(1, juce::MidiMessage::noteOn(1, 60, juce::uint8{100}));
    std::array<std::array<float, kBlock>, 2> audio;
    const std::array out{audio[0].data(), audio[1].data()};
    for (int i = 0; i < 100; ++i) nested.Play(out.data(), 2, kBlock, 0.0);
    EXPECT_NEAR(audio[0].back(), 0.625f, 1e-6f);
  }
}

// The app never asks for it, but it mustn't hang or crash either.
TEST_F(RoutingTest, SoundThatWouldComeBackIsLeftOut) {
  Tone tone(0.25f);
  rack.SetChains({{1, {.out = {kBus}}},
                  {kBus, {.bus = true, .out = {kOther}}},
                  {kOther, {.bus = true, .sends = {{kBus}, {kOther}}}}});
  rack.Add(1, tone);
  Press(1);
  EXPECT_EQ(Settles()[0], 0.25f);
}

TEST_F(RoutingTest, WhatHasNoBusToGoToGoesIntoTheMix) {
  Tone tone(0.25f);
  rack.SetChains({{1, {.out = {kBus}, .sends = {{kOther}}}}});
  rack.Add(1, tone);
  Press(1);
  EXPECT_EQ(Settles()[0], 0.25f);
}

TEST_F(RoutingTest, ABusHasATrackOnce) {
  Tone tone(0.25f);
  rack.SetChains({{1, {.out = {kBus}, .sends = {{kBus}, {kOther}, {kOther}}}},
                  {kBus, {.bus = true}},
                  {kOther, {.bus = true}}});
  rack.Add(1, tone);
  Press(1);
  EXPECT_EQ(Settles()[0], 0.5f);
}

// Its first note isn't faded in.
TEST_F(RoutingTest, ANewTrackIsThereFromItsFirstSample) {
  Tone tone(0.25f);
  Hear(10);
  rack.SetChains({{1, {.out = {kBus}}}, {kBus, {.bus = true}}});
  rack.Add(1, tone);
  Press(1);
  heard = {};
  Hear();
  EXPECT_EQ(heard[0][0], 0.25f);
}

TEST_F(RoutingTest, ANewTrackIsNeverLouderThanItsRoutes) {
  Tone tone(0.25f);
  rack.SetChains({{1, {.out = {kMix, 0.0f}, .sends = {{kBus, 0.5f}}}}, {kBus, {.bus = true}}});
  Hear(10);
  rack.Add(1, tone);
  Press(1);
  heard = {};
  Hear(100);
  EXPECT_EQ(*std::ranges::max_element(heard[0]), 0.125f);
}

TEST_F(RoutingTest, ASidechainHearsATrackBeforeItsVolumeAndMute) {
  Tone kick(0.25f), bass(0.5f);
  Minus minus;
  rack.SetMix(1, {.mute = true});
  rack.SetChains({{2, {{{10, true, 1}}}}});
  rack.Add(2, bass);  // Whichever is there first.
  rack.Add(1, kick);
  rack.Add(10, minus);
  Press(2);
  EXPECT_EQ(Settles(), (Sides{0.5f, 0.25f}));
  Press(1);
  EXPECT_EQ(Settles(), (Sides{0.25f, 0.125f}));
  rack.SetMix(1, {});
  EXPECT_EQ(Settles(), (Sides{0.5f, 0.25f}));
}

TEST_F(RoutingTest, ASidechainOnTheMixOrABusHearsABusOrATrack) {
  Tone one(0.25f), two(0.125f);
  Minus on_bus, on_mix;
  rack.SetChains(
      {{1, {.out = {kBus}}}, {kBus, {{{10, true, 2}}, false, true}}, {kMix, {{{11, true, kBus}}}}});
  rack.Add(1, one);
  rack.Add(2, two);
  rack.Add(10, on_bus);
  rack.Add(11, on_mix);
  Press(1);
  Press(2);
  // The bus has 0.125, and the mix 0.25 but for that.
  EXPECT_NEAR(Settles()[0], 0.125f, 1e-6f);
}

TEST_F(RoutingTest, ASidechainHearsNothingOnceWhatItHeardHasGone) {
  Tone kick(0.25f), bass(0.5f);
  Minus minus;
  rack.SetChains({{1, {.out = {kMix, 0.0f}}}, {2, {{{10, true, 1}}}}});
  rack.Add(1, kick);
  rack.Add(2, bass);
  rack.Add(10, minus);
  Press(1);
  Press(2);
  EXPECT_EQ(Settles()[0], 0.25f);
  While([&] { rack.SetChains({{1, {.out = {kMix, 0.0f}}}, {2, {{{10}}}}}); });
  EXPECT_EQ(Settles()[0], 0.5f);
  While([&] { rack.SetChains({{1, {.out = {kMix, 0.0f}}}, {2, {{{10, true, 1}}}}}); });
  EXPECT_EQ(Settles()[0], 0.25f);
  While([&] { rack.Remove(1); });
  EXPECT_EQ(Settles()[0], 0.5f);
}

// Once for each way to the mix, all at one time, and as much as each adds.
TEST_F(RoutingTest, WhateverWayItTakesSoundArrivesAtOnce) {
  class Click final : public testing::Instrument {
   public:
    void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override {
      for (const auto event : midi)
        if (event.getMessage().isNoteOn())
          for (int c = 0; c < 2; ++c) audio.setSample(c, event.samplePosition, 0.25f);
    }
  } one, two, three;
  one.setLatencySamples(0);
  Effect on_one(1.0f, 0.0f, 30), on_bus(1.0f, 0.0f, 200), on_other(1.0f, 0.0f, 70),
      on_mix(1.0f, 0.0f, 11);
  rack.SetChains({{1, {{{10}}, false, false, {kMix}, {{kBus}, {kOther}}}},
                  {2, {.out = {kBus}}},
                  {kBus, {{{11}}, false, true, {kMix}, {{kOther}}}},
                  {kOther, {{{12}}, false, true}},
                  {kMix, {{{13}}}}});
  rack.Add(1, one);
  rack.Add(2, two);
  rack.Add(3, three);
  rack.Add(10, on_one);
  rack.Add(11, on_bus);
  rack.Add(12, on_other);
  rack.Add(13, on_mix);
  EXPECT_EQ(rack.latency().tracks, 300);
  EXPECT_EQ(rack.latency().mix, 11);
  EXPECT_EQ(rack.Arrives(1), 300);
  EXPECT_EQ(rack.Arrives(2), 30);
  Hear(10);
  for (const int track : {1, 2, 3}) Press(track);
  heard = {};
  Hear(20);
  std::vector<int> at;
  for (size_t i = 0; i < heard[0].size(); ++i)
    if (heard[0][i] != 0.0f) at.push_back(static_cast<int>(i));
  EXPECT_EQ(at, std::vector{311});
  // 1 by itself, by each bus, and by both. 2 by its bus and by both. And 3.
  EXPECT_NEAR(heard[0][311], 0.25f * (4 + 2 + 1), 1e-6f);
}

// So that what goes through it and what ducks it are of the same moment.
TEST_F(RoutingTest, ASidechainIsInTimeWithWhatItActsOn) {
  for (const auto& [late_kick, late_before] :
       {std::pair{100, 0}, std::pair{0, 100}, std::pair{70, 70}, std::pair{0, 0}}) {
    Rack rack(board);
    rack.Prepare(48000, kBlock);
    Hum bass, kick;  // The same, so nothing is left.
    Effect on_kick(1.0f, 0.0f, late_kick), before(1.0f, 0.0f, late_before);
    Minus minus(40);
    rack.SetChains({{1, {{{10}}, false, false, {kMix, 0.0f}}}, {2, {{{11}, {12, true, 1}}}}});
    rack.Add(1, kick);
    rack.Add(2, bass);
    rack.Add(10, on_kick);
    rack.Add(11, before);
    rack.Add(12, minus);
    std::array<std::array<float, kBlock>, 2> audio;
    const std::array out{audio[0].data(), audio[1].data()};
    for (int i = 0; i < 100; ++i) rack.Play(out.data(), 2, kBlock, 0.0);
    for (const float sample : audio[0]) ASSERT_NEAR(sample, 0.0f, 1e-6f);
  }
}

TEST_F(RoutingTest, NothingClicksAsRoutesComeAndGo) {
  rack.Prepare(48000, 48000);  // Or it gives up on a machine that is slow.
  Hum hum;
  Effect late(1.0f, 0.0f, 500);
  const Chain bus{.bus = true};
  rack.SetChains({{1, {}}, {kBus, bus}});
  rack.Add(1, hum);
  Hear(100);
  heard = {};
  const auto change = [&](const Chains& chains) { While([&] { rack.SetChains(chains); }); };
  change({{1, {.out = {kBus}}}, {kBus, bus}});
  change({{1, {.out = {kBus}, .sends = {{kOther, 0.5f}}}}, {kBus, bus}, {kOther, bus}});
  change({{1, {.out = {kBus}, .sends = {{kOther}}}}, {kBus, bus}, {kOther, {{{10}}, false, true}}});
  While([&] { rack.Add(10, late); });
  change({{1, {.out = {kBus, 0.0f}, .sends = {{kOther}}}},
          {kBus, bus},
          {kOther, {{{10}}, false, true}}});
  change({{1, {}}, {kBus, bus}, {kOther, {{{10}}, false, true}}});
  change({{1, {}}});
  // The whole of it comes or goes in 10 ms, twice over at most, and the tone moves by little.
  EXPECT_LT(Jump(), 0.25f * 2 / 480 + 0.25f * 0.012f);
}

TEST_F(RoutingTest, NothingClicksAsWhatASidechainHearsChangesOrGoes) {
  for (const bool mute : {false, true}) {  // Muted, its own fade is over at once.
    rack.Prepare(48000, 48000);
    Tone kick(0.25f), snare(0.125f), bass(0.5f);
    Minus minus;
    rack.SetMix(1, {.mute = mute});
    const auto hears = [&](int number) {
      rack.SetChains(
          {{1, {.out = {kMix, 0.0f}}}, {3, {.out = {kMix, 0.0f}}}, {2, {{{10, true, number}}}}});
    };
    hears(1);
    rack.Add(1, kick);
    rack.Add(2, bass);
    rack.Add(3, snare);
    rack.Add(10, minus);
    for (const int number : {1, 2, 3}) Press(number);
    Hear(100);
    heard = {};
    Hear();
    While([&] { hears(3); });
    While([&] { hears(1); });
    While([&] { rack.Remove(1); });
    EXPECT_LT(Jump(), 0.25f * 2 / 480 + 0.001f) << mute;
    While([&] {
      for (const int number : {2, 3, 10}) rack.Remove(number);
    });
  }
}

TEST_F(RoutingTest, ASidechainOfOneChannelHearsBothSides) {
  Tone kick(0.25f), bass(0.5f);
  Minus minus(0, juce::AudioChannelSet::mono());
  rack.SetChains({{1, {.out = {kMix, 0.0f}}}, {2, {{{10, true, 1}}}}});
  rack.Add(1, kick);
  rack.Add(2, bass);
  rack.Add(10, minus);
  Press(1);
  Press(2);
  EXPECT_EQ(Settles()[0], 0.5f - 0.1875f);
}

TEST_F(RoutingTest, ASidechainHearsNothingOfATrackWithACrashedEffect) {
  Tone kick(0.25f), bass(0.5f);
  Minus minus;
  rack.SetChains({{1, {.silent = true}}, {2, {{{10, true, 1}}}}});
  rack.Add(1, kick);
  rack.Add(2, bass);
  rack.Add(10, minus);
  Press(1);
  Press(2);
  EXPECT_EQ(Settles()[0], 0.5f);
}

TEST_F(RoutingTest, ATrackCanLoseItsChainWhileItsBusStays) {
  Tone tone(0.25f);
  rack.SetChains({{1, {.sends = {{kBus}}}}, {kBus, {.bus = true}}});
  rack.Add(1, tone);
  Press(1);
  EXPECT_EQ(Settles()[0], 0.5f);
  rack.SetChains({{kBus, {.bus = true}}});
  EXPECT_EQ(Settles()[0], 0.25f);
}

// The track waits for the late one on its way there.
TEST_F(RoutingTest, ABusThatHasGoneAndComesBackHoldsNothing) {
  rack.Prepare(48000, 48000);
  Tone tone(0.25f), other(0.25f);
  Effect late(1.0f, 0.0f, 500);
  const Chains with{
      {1, {.out = {kBus}}}, {2, {.links = {{10}}, .out = {kBus}}}, {kBus, {.bus = true}}};
  rack.SetChains(with);
  rack.Add(1, tone);
  rack.Add(2, other);
  rack.Add(10, late);
  Press(1);
  EXPECT_EQ(Settles()[0], 0.25f);
  While([&] { rack.SetChains({{2, {{{10}}}}}); });
  LetGo(1);
  EXPECT_EQ(Settles()[0], 0.0f);
  heard = {};
  While([&] { rack.SetChains(with); });
  EXPECT_EQ(*std::ranges::max_element(heard[0]), 0.0f);
}

TEST_F(RoutingTest, NothingClicksAsAChainThatIsHeardFallsSilentAndComesBack) {
  rack.Prepare(48000, 48000);
  Tone kick(0.25f), bass(0.5f);
  Minus minus;
  const auto silence = [&](bool one, bool all) {
    rack.SetChains({{kMix, {.silent = all}},
                    {1, {.silent = one, .out = {kMix, 0.0f}}},
                    {2, {{{10, true, 1}}}}});
  };
  silence(false, false);
  rack.Add(1, kick);
  rack.Add(2, bass);
  rack.Add(10, minus);
  Press(1);
  Press(2);
  Hear(100);
  heard = {};
  Hear();
  While([&] { silence(true, false); });
  EXPECT_EQ(heard[0].back(), 0.5f);
  While([&] { silence(false, false); });
  EXPECT_EQ(heard[0].back(), 0.25f);
  While([&] { silence(false, true); });
  EXPECT_EQ(heard[0].back(), 0.0f);
  While([&] { silence(false, false); });
  EXPECT_LT(Jump(), 0.5f / 480 + 0.001f);
}

// So that what is on it can be taken away unheard.
TEST_F(RoutingTest, AChainIsSilentOnceItWasToldToBe) {
  for (const int owner : {1, kBus, kMix}) {
    rack.Prepare(48000, 48000);
    Tone tone(0.25f);
    Effect quieter(0.125f);
    Chains chains{{1, {.out = {kBus}}}, {kBus, {.bus = true}}};
    chains[owner].links = {{10}};
    rack.SetChains(chains);
    rack.Add(1, tone);
    rack.Add(10, quieter);
    Press(1);
    EXPECT_EQ(Settles()[0], 0.03125f);
    heard = {};
    While([&] {
      auto silent = chains;
      silent[owner].silent = true;
      rack.SetChains(silent);
      rack.Remove(10);
      rack.Add(10, quieter);
      rack.SetChains(chains);
    });
    EXPECT_LE(*std::ranges::max_element(heard[0]), 0.03125f) << owner;
    EXPECT_EQ(heard[0].back(), 0.03125f) << owner;
    While([&] {
      rack.Remove(1);
      rack.Remove(10);
    });
  }
}

TEST_F(RoutingTest, ABusWithACrashedEffectIsSilent) {
  Tone one(0.25f), two(0.5f);
  rack.SetChains({{1, {.out = {kBus}}}, {kBus, {.silent = true, .bus = true}}});
  rack.Add(1, one);
  rack.Add(2, two);
  Press(1);
  Press(2);
  EXPECT_EQ(Settles()[0], 0.5f);
}

TEST_F(RoutingTest, ATapHasWhatGoesIntoTheBusAndTheBusWhatItAdds) {
  Tone tone(0.25f);
  Effect twice(2.0f);
  rack.SetMix(1, {.volume = kHalf});
  rack.SetChains({{1, {.out = {kBus}, .sends = {{kOther}}}},
                  {kBus, {{{10}}, false, true}},
                  {kOther, {.bus = true}}});
  rack.Add(1, tone);
  rack.Add(10, twice);
  Press(1);
  std::array<std::array<float, kBlock>, 4> own;
  const std::array first{own[0].data(), own[1].data()}, second{own[2].data(), own[3].data()};
  const std::array taps{Rack::Tap{1, first.data()}, Rack::Tap{kBus, second.data()}};
  Hear(100, taps);
  EXPECT_NEAR(own[0].back(), 0.125f, 1e-6f);
  EXPECT_NEAR(own[2].back(), 0.25f, 1e-6f);
  EXPECT_NEAR(heard[0].back(), 0.375f, 1e-6f);
}

TEST_F(RoutingTest, WorksOnALongBlockAndAnotherRate) {
  Tone tone(0.25f);
  Minus minus;
  const Chains chains{{1, {.out = {kBus}}}, {kBus, {{{10, true, 1}}, false, true}}};
  rack.SetChains(chains);
  rack.Add(1, tone);
  rack.Add(10, minus);
  Hear();
  rack.Prepare(96000, 1024);
  Press(1);
  std::array<std::vector<float>, 2> audio;
  for (auto& side : audio) side.resize(5000);
  const std::array out{audio[0].data(), audio[1].data()};
  rack.Play(out.data(), 2, 5000, 0.0);
  rack.Play(out.data(), 2, 5000, 0.0);
  for (const float sample : audio[0]) ASSERT_EQ(sample, 0.0f);  // All of it was taken away.
}

TEST_F(RoutingTest, NothingAllocatesWhileItPlays) {
  Tone one(0.25f), two(0.5f);
  Effect late(1.0f, 0.0f, 100);
  Minus minus(10);
  rack.Add(1, one);
  rack.Add(2, two);
  std::array<std::array<float, kBlock>, 2> audio;
  const std::array out{audio[0].data(), audio[1].data()};
  const auto play = [&] {
    for (int i = 0; i < 50; ++i) rack.Play(out.data(), 2, kBlock, 0.0);
  };
  rack.SetChains({{1, {.out = {kBus}, .sends = {{kOther, 0.5f}}}},
                  {2, {{{11, true, 1}}}},
                  {kBus, {{{10}}, false, true}},
                  {kOther, {.bus = true}}});
  rack.Add(10, late);
  rack.Add(11, minus);
  EXPECT_EQ(audio::testing::AllocationsIn(play), 0);
}

// For the thread sanitizer.
TEST_F(RoutingTest, RoutesChangeWhileItPlays) {
  Tone tone(0.25f);
  rack.Add(1, tone);
  std::atomic<bool> done = false;
  std::thread audio([&] {
    while (!done) Hear();
  });
  for (int i = 0; i < 40; ++i) {
    Effect effect(1.0f, 0.0f, i);
    rack.SetChains({{1, {.out = {kBus}, .sends = {{kOther}}}},
                    {kBus, {{{10}}, false, true}},
                    {kOther, {.bus = true}}});
    rack.Add(10, effect);
    rack.SetMix(kBus, {.pan = i / 40.0});
    rack.SetChains({{1, {.sends = {{kBus}}}}, {kBus, {{{10}}, false, true}}});
    rack.Remove(10);
    rack.SetChains({});
  }
  done = true;
  audio.join();
}

}  // namespace
}  // namespace engine
