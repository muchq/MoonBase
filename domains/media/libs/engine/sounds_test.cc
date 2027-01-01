#include <gtest/gtest.h>

#include <array>
#include <memory>
#include <vector>

#include "domains/media/libs/audio/testing/allocations.h"
#include "domains/media/libs/engine/chain.h"
#include "domains/media/libs/engine/rack.h"
#include "domains/media/libs/engine/testing/rack_test.h"
#include "domains/media/libs/engine/testing/wav.h"

namespace engine {
namespace {

using testing::Effect;
using testing::kBlock;
using testing::kHalf;
using testing::Ramp;
using testing::Tone;

constexpr int kTrack = -20, kBus = -21, kOther = -22;
constexpr int kBeat = 24000;  // In samples, at 120.

class SoundsTest : public testing::RackTest {
 protected:
  static std::shared_ptr<const Recording> Of(juce::AudioBuffer<float> audio) {
    return std::make_shared<const Recording>(48000, std::move(audio));
  }
  // One that is as loud all along, on both sides.
  static std::shared_ptr<const Recording> Level(float level, int samples = 4 * kBeat) {
    return Of(Ramp(samples, level, 0.0f, 1));
  }
  float Left(int at) const { return heard[0][static_cast<size_t>(at)]; }
};

TEST_F(SoundsTest, ATrackWithoutAnInstrumentPlaysThemThroughItsEffectsAndItsVolume) {
  Effect effect(3.0f);
  rack.SetChains(
      {{kTrack, {.links = {{10}}, .bus = true, .out = {kBus}, .sends = {{kOther, 0.5f}}}},
       {kBus, {.bus = true}},
       {kOther, {.bus = true}}});
  rack.Add(10, effect);
  rack.SetMix(kTrack, {.volume = kHalf});
  rack.SetMix(kBus, {.volume = kHalf});
  rack.SetSounds(kTrack, {{Level(0.25f), 0, 4 * kTicksPerBeat}});
  EXPECT_EQ(Settles()[0], 0.0f);  // Until the song plays.
  rack.PlaySong(0);
  EXPECT_FLOAT_EQ(Settles()[0], 0.25f * 3.0f * 0.5f * (0.5f + 0.5f));
}

TEST_F(SoundsTest, EachBeginsOnItsSampleAtAnyTempo) {
  rack.SetChains({{kTrack, {.bus = true}}});
  rack.SetSounds(kTrack, {{Level(0.25f), kTicksPerBeat, kTicksPerBeat}});
  rack.SetTimeline({.tempo = {{0, 240}}});
  rack.PlaySong(0);
  Hear(200);
  EXPECT_EQ(Left(kBeat / 2 - 1), 0.0f);
  EXPECT_EQ(Left(kBeat / 2), 0.25f);
}

TEST_F(SoundsTest, EachKeepsItsPaceAcrossAChangeOfTempoAndBeginsOnItsSampleAfterIt) {
  rack.SetChains({{kTrack, {.bus = true}}});
  rack.SetTimeline({.tempo = {{0, 120}, {kTicksPerBeat, 240}}});
  rack.SetSounds(kTrack, {{Of(Ramp(30000, 0.0f, 1e-5f)), 0, 2 * kTicksPerBeat},
                          {Level(0.5f), 2 * kTicksPerBeat, kTicksPerBeat}});
  rack.PlaySong(0);
  Hear(600);
  for (int i = 0; i < 30000; ++i) ASSERT_EQ(Left(i), 1e-5f * static_cast<float>(i)) << i;
  EXPECT_EQ(Left(kBeat + kBeat / 2 - 1), 0.0f);
  EXPECT_EQ(Left(kBeat + kBeat / 2), 0.5f);
}

// A later sound has to wait for what comes to its track late.
TEST_F(SoundsTest, IsInTimeWithALateTrackThatComesToIt) {
  constexpr int kLate = 1000;
  Tone late(0.5f, kLate), other(0.25f, 2 * kLate);
  rack.SetChains({{kTrack, {.bus = true}}, {1, {.out = {kTrack}}}});
  rack.Add(1, late);
  rack.Add(2, other);
  rack.SetSounds(kTrack, {{Level(0.25f), 0, kTicksPerBeat}});
  rack.PlaySong(0);
  Hear(100);
  EXPECT_EQ(Left(2 * kLate - 1), 0.0f);
  EXPECT_EQ(Left(2 * kLate), 0.25f);
}

TEST_F(SoundsTest, ALoopPlaysItEachTimeOnItsSample) {
  rack.SetChains({{kTrack, {.bus = true}}});
  rack.SetSounds(kTrack, {{Of(Ramp(100, 0.5f, 0.0f)), 0, kTicksPerBeat}});
  rack.SetTimeline({.loop = Loop{0, kTicksPerBeat}});
  rack.PlaySong(0);
  Hear(4 * kBeat / kBlock);
  for (int round = 0; round < 4; ++round) {
    EXPECT_EQ(Left(round * kBeat), 0.5f) << round;
    EXPECT_EQ(Left(round * kBeat + 99), 0.5f) << round;
    EXPECT_EQ(Left(round * kBeat + 100), 0.0f) << round;
  }
}

TEST_F(SoundsTest, StoppingTheSongDoesNotClick) {
  rack.SetChains({{kTrack, {.bus = true}}});
  rack.SetSounds(kTrack, {{Level(0.5f), 0, 4 * kTicksPerBeat}});
  rack.PlaySong(0);
  Hear(10);
  heard = {};
  rack.StopSong();
  Hear(20);
  EXPECT_NEAR(Left(0), 0.5f, 0.01f);  // It goes on from there.
  EXPECT_LT(Jump(), 0.02f);
  EXPECT_EQ(heard[0].back(), 0.0f);
}

TEST_F(SoundsTest, NothingIsLeftOfThemOnceTheOutputStartsAgain) {
  rack.SetChains({{kTrack, {.bus = true}}});
  rack.SetSounds(kTrack, {{Level(0.5f), 0, 4 * kTicksPerBeat}});
  rack.PlaySong(0);
  Hear(10);
  rack.StopSong();
  rack.Prepare(48000, kBlock);
  heard = {};
  Hear();
  EXPECT_EQ(Left(0), 0.0f);
}

TEST_F(SoundsTest, OneAtAnotherRateThanThisPlaysAtIsSilent) {
  rack.SetChains({{kTrack, {.bus = true}}});
  rack.SetSounds(kTrack, {{Level(0.5f), 0, 4 * kTicksPerBeat}});
  rack.Prepare(44100, kBlock);
  rack.PlaySong(0);
  EXPECT_EQ(Settles()[0], 0.0f);
}

TEST_F(SoundsTest, AnInstrumentHasNone) {
  Tone tone(0.5f);
  rack.Add(1, tone);
  rack.SetSounds(1, {{Level(0.25f), 0, 4 * kTicksPerBeat}});
  rack.PlaySong(0);
  EXPECT_EQ(Settles()[0], 0.0f);
}

TEST_F(SoundsTest, WhatIsRemovedIsNotKept) {
  auto level = Level(0.5f);
  const std::weak_ptr kept = level;
  rack.SetChains({{kTrack, {.bus = true}}});
  rack.SetSounds(kTrack, {{std::move(level), 0, kTicksPerBeat}});
  Hear();
  rack.SetSounds(kTrack, {});
  rack.SetMix(kTrack, {});
  EXPECT_TRUE(kept.expired());
}

TEST_F(SoundsTest, NothingAllocatesWhileTheyPlay) {
  rack.SetChains({{kTrack, {.bus = true}}});
  rack.SetSounds(kTrack, {{Level(0.5f), 0, 10, 0.1}, {Level(0.25f), 5, kTicksPerBeat}});
  rack.SetTimeline({.loop = Loop{0, 100}});
  rack.PlaySong(0);
  std::array<std::array<float, kBlock>, 2> audio;
  const std::array out{audio[0].data(), audio[1].data()};
  EXPECT_EQ(audio::testing::AllocationsIn([&] {
              for (int i = 0; i < 100; ++i) rack.Play(out.data(), 2, kBlock, 0.0);
            }),
            0);
  EXPECT_NE(audio[0][0], 0.0f);
}

// For the thread sanitizer.
TEST_F(SoundsTest, TheyChangeWhileTheyPlay) {
  rack.SetChains({{kTrack, {.bus = true}}});
  rack.PlaySong(0);
  While([&] {
    for (int i = 0; i < 100; ++i) {
      rack.SetSounds(kTrack, {{Level(0.5f, 1000), i, kTicksPerBeat}});
      rack.SetTimeline({.tempo = {{0, 100.0 + i}}});
    }
  });
}

}  // namespace
}  // namespace engine
