#include "domains/media/libs/engine/sound_player.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <numbers>
#include <random>
#include <vector>

#include "domains/media/libs/audio/testing/allocations.h"
#include "domains/media/libs/engine/sound_file.h"
#include "domains/media/libs/engine/testing/wav.h"

namespace engine {
namespace {

using testing::Ramp;

constexpr int kRate = 48000;
constexpr int kBeat = kRate / 2;       // In samples, at 120.
constexpr Tick kTick = kTicksPerBeat;  // Of a beat.

std::shared_ptr<const Recording> Of(juce::AudioBuffer<float> audio, double rate = kRate) {
  return std::make_shared<const Recording>(rate, std::move(audio));
}
std::shared_ptr<const Recording> Hum(int samples) {
  juce::AudioBuffer<float> audio(1, samples);
  for (int i = 0; i < samples; ++i)
    audio.setSample(0, i, 0.5f * static_cast<float>(std::cos(i * 0.01)));
  return Of(std::move(audio));
}

class SoundPlayerTest : public ::testing::Test {
 protected:
  void Set(std::vector<PlacedSound> all, double bpm = 120) {
    sounds = std::make_unique<TimedSounds>(std::move(all), TempoMap({{0, bpm}}));
    ++edit;
  }
  void Play(int samples, bool plays = true) {
    for (auto& side : heard) side.resize(side.size() + static_cast<size_t>(samples));
    const size_t at = heard[0].size() - static_cast<size_t>(samples);
    const std::array to{heard[0].data() + at, heard[1].data() + at};
    player.Play(*sounds, edit, place, by, plays, to.data(), samples);
    if (plays) place += samples;
  }
  // The greatest difference between neighbours on the left.
  float Jump() const {
    float jump = 0.0f;
    for (size_t i = 1; i < heard[0].size(); ++i)
      jump = std::max(jump, std::abs(heard[0][i] - heard[0][i - 1]));
    return jump;
  }

  std::unique_ptr<TimedSounds> sounds;
  int edit = 0;
  SoundPlayer player;
  std::int64_t place = 0;
  Samples by{0.0, kRate};
  std::array<std::vector<float>, 2> heard;
};

TEST_F(SoundPlayerTest, HasEachSampleOfAFileWhereItIs) {
  Set({{Of(Ramp(1000, 0.1f, 0.0001f)), kTick, kTick}});
  Play(2 * kBeat);
  for (int i = 0; i < 2 * kBeat; ++i) {
    const int into = i - kBeat;
    const float wanted =
        into >= 0 && into < 1000 ? 0.1f + 0.0001f * static_cast<float>(into) : 0.0f;
    ASSERT_EQ(heard[0][static_cast<size_t>(i)], wanted) << i;
    ASSERT_EQ(heard[1][static_cast<size_t>(i)], -wanted) << i;
  }
}

TEST_F(SoundPlayerTest, OneChannelIsOnBothSides) {
  Set({{Of(Ramp(100, 0.5f, 0.0f, 1)), 0, kTick}});
  Play(50);
  EXPECT_EQ(heard[0][49], 0.5f);
  EXPECT_EQ(heard[1][49], 0.5f);
}

TEST_F(SoundPlayerTest, SoundsTogetherAddUp) {
  const auto half = Of(Ramp(100, 0.5f, 0.0f)), quarter = Of(Ramp(100, 0.25f, 0.0f));
  Set({{half, 0, kTick}, {quarter, 0, kTick}});
  Play(50);
  EXPECT_EQ(heard[0][49], 0.75f);
}

// One that is long still sounds though others that began after it are over.
TEST_F(SoundPlayerTest, FindsALongOneBehindShortOnes) {
  Set({{Of(Ramp(4 * kBeat, 0.5f, 0.0f)), 0, 4 * kTick},
       {Of(Ramp(10, 0.25f, 0.0f)), kTick / 2, kTick},
       {Of(Ramp(10, 0.25f, 0.0f)), kTick, kTick}});
  place = 3 * kBeat;
  Play(2000);
  EXPECT_EQ(heard[0].back(), 0.5f);
}

TEST_F(SoundPlayerTest, OneCutInTwoSoundsAsItDid) {
  const auto hum = Hum(4 * kBeat);
  Set({{hum, 0, 4 * kTick}});
  Play(4 * kBeat);
  const auto whole = heard;
  heard = {};
  place = 0;
  player = {};
  Set({{hum, 0, kTick + 1}, {hum, kTick + 1, 3 * kTick - 1, 0.5 * (1.0 + 1.0 / kTick)}});
  Play(4 * kBeat);
  EXPECT_EQ(heard, whole);
}

// Where a tick is no whole number of samples, and the song didn't begin on one either.
TEST_F(SoundPlayerTest, NoSampleIsLostOrDoubledWhereOneIsCut) {
  constexpr double kBpm = 130, kTickSeconds = 60 / kBpm / kTick;
  const auto ramp = Of(Ramp(5000, 0.1f, 0.0001f));
  for (const double origin : {0.0, 0.3 / kRate, -0.4 / kRate})
    for (const Tick at : {3, 7})
      for (const Tick cut : {6, 7, 8, 11}) {
        SCOPED_TRACE(::testing::Message() << origin << ' ' << at << ' ' << cut);
        by.origin = origin;
        const auto play = [&](const std::vector<PlacedSound>& all) {
          heard = {};
          place = 0;
          player = {};
          Set(all, kBpm);
          Play(4000);
          return heard;
        };
        const auto whole = play({{ramp, at, 100}});
        EXPECT_EQ(play({{ramp, at, cut}, {ramp, at + cut, 100 - cut, cut * kTickSeconds}}), whole);
      }
}

TEST_F(SoundPlayerTest, OneThatRepeatsGoesRoundOnTheNextSample) {
  const auto ramp = Ramp(700, 0.1f, 0.0001f);
  Set({{Of(ramp), kTick, kTick, 100.0 / kRate, true}});
  for (int at = 0; at < 2 * kBeat; at += 480) Play(480);
  for (int i = 0; i < kBeat; ++i) {
    // As it begins partway, it takes a moment to be as loud.
    if (i > 2000)
      ASSERT_EQ(heard[0][static_cast<size_t>(kBeat + i)], ramp.getSample(0, (i + 100) % 700)) << i;
  }
}

// However long or short it is, and whatever the blocks.
TEST_F(SoundPlayerTest, OneFromAnotherRateGoesRoundWithoutASeam) {
  const auto file = juce::File(::testing::TempDir()).getChildFile("seam.wav");
  for (const int samples : {82688, 1000, 90, 7}) {
    SCOPED_TRACE(samples);
    testing::WriteSound(file, Ramp(samples, 0.5f, 0.0f), 44100);
    juce::String error;
    const auto recording = ReadRecording(file, kRate, error);
    ASSERT_NE(recording, nullptr) << error;
    Set({{recording, 0, 40 * kTick, 0.0, true}});
    heard = {};
    player = {};
    place = 0;
    while (place < 200000) Play(480);
    for (size_t c = 0; c < 2; ++c)
      for (size_t i = 0; i < heard[c].size(); ++i)
        ASSERT_NEAR(heard[c][i], c == 0 ? 0.5f : -0.5f, 1e-3f) << i;
  }
  file.deleteFile();
}

// The sine has a whole number of turns.
TEST_F(SoundPlayerTest, ASineFromAnotherRateGoesOnAcrossTheSeam) {
  const auto file = juce::File(::testing::TempDir()).getChildFile("seam.wav");
  juce::AudioBuffer<float> sine(1, 4410);
  for (int i = 0; i < 4410; ++i)
    sine.setSample(
        0, i, 0.5f * std::sin(static_cast<float>(i) * juce::MathConstants<float>::twoPi / 441));
  testing::WriteSound(file, sine, 44100);
  juce::String error;
  Set({{ReadRecording(file, kRate, error), 0, 40 * kTick, 0.0, true}});
  while (place < 30000) Play(480);
  for (size_t i = 0; i < heard[0].size(); ++i)
    ASSERT_NEAR(
        heard[0][i],
        0.5f * std::sin(static_cast<float>(i % 480) * juce::MathConstants<float>::twoPi / 480),
        1e-3f)
        << i;
  file.deleteFile();
}

TEST_F(SoundPlayerTest, OneThatRepeatsCanBeComeToInAnyRound) {
  const auto ramp = Ramp(700, 0.1f, 0.0001f);
  Set({{Of(ramp), 0, 2 * kTick, 0.0, true}});
  place = 7 * 700 + 699;
  Play(2000);
  for (int i = 1500; i < 2000; ++i)
    ASSERT_EQ(heard[0][static_cast<size_t>(i)], ramp.getSample(0, (i + 699) % 700)) << i;
}

TEST_F(SoundPlayerTest, OneThatRepeatsEndsWhereItIsCutWithoutAClick) {
  Set({{Of(Ramp(700, 0.5f, 0.0f)), 0, kTick, 0.0, true}});
  Play(2 * kBeat);
  EXPECT_EQ(heard[0][kBeat - 1], 0.5f);
  EXPECT_LT(Jump(), 0.02f);
  EXPECT_EQ(heard[0].back(), 0.0f);
}

TEST_F(SoundPlayerTest, OneWithNothingInItRepeatsNothing) {
  Set({{Of(juce::AudioBuffer<float>(1, 0)), 0, kTick, 0.0, true}});
  Play(2000);
  EXPECT_EQ(heard[0].back(), 0.0f);
}

TEST_F(SoundPlayerTest, NothingClicksWhereItIsCut) {
  const auto hum = Hum(kRate);
  Set({{hum, kTick, kTick / 2, 0.1}});
  Play(3 * kBeat);
  EXPECT_LT(Jump(), 0.02f);
  EXPECT_GT(std::abs(heard[0][kBeat + 2000]), 0.01f);
  EXPECT_EQ(heard[0][2 * kBeat], 0.0f);  // And it is over soon.
}

TEST_F(SoundPlayerTest, WhatBeginsWithItsFileStaysSharp) {
  Set({{Of(Ramp(100, 1.0f, 0.0f)), kTick, kTick}});
  Play(kBeat + 50);
  EXPECT_EQ(heard[0][kBeat - 1], 0.0f);
  EXPECT_EQ(heard[0][kBeat], 1.0f);
}

TEST_F(SoundPlayerTest, NothingClicksAsTheSongStartsStopsOrJumps) {
  Set({{Hum(kRate), 0, 2 * kTick}});
  Play(64, false);
  place = 1000;
  Play(1000);
  Play(1000, false);
  EXPECT_EQ(heard[0].back(), 0.0f);
  Play(1000);
  place = 20100;
  Play(1000);
  EXPECT_LT(Jump(), 0.02f);
}

// The end of one round of a loop dies away over the start of the next.
TEST_F(SoundPlayerTest, AfterAJumpWhatBeginsThereStaysSharpToo) {
  Set({{Of(Ramp(kRate, 0.25f, 0.0f)), 0, 2 * kTick}});
  Play(1000);
  place = 0;
  Play(1000);
  EXPECT_NEAR(heard[0][1000], 0.5f, 1e-6f);
  EXPECT_EQ(heard[0].back(), 0.25f);
}

TEST_F(SoundPlayerTest, AnEditThatLeavesASoundAloneIsNotHeard) {
  const auto hum = Hum(kRate);
  Set({{hum, 0, 2 * kTick}});
  Play(5000);
  const auto whole = heard;
  heard = {};
  place = 0;
  player = {};
  Play(2000);
  Set({{hum, 0, 2 * kTick}, {hum, 8 * kTick, kTick}});
  Play(3000);
  EXPECT_EQ(heard, whole);
}

TEST_F(SoundPlayerTest, NothingClicksAsASoundGoesWhileItPlays) {
  Set({{Hum(kRate), 0, 2 * kTick}});
  Play(1000);
  Set({});
  Play(1000);
  EXPECT_LT(Jump(), 0.02f);
  EXPECT_EQ(heard[0].back(), 0.0f);
}

TEST_F(SoundPlayerTest, BlocksMakeNoDifference) {
  const auto hum = Hum(kRate);
  Set({{hum, 0, 700},
       {hum, 100, 300, 0.1},
       {hum, 400, 9, 0.2},
       {hum, 405, 9, 0.3},
       {Of(Ramp(3000, 0.25f, 0.0f)), 500, 2 * kTick}});
  Play(kRate);
  const auto whole = heard;
  heard = {};
  place = 0;
  player = {};
  std::minstd_rand random(1);
  for (int left = kRate; left > 0;) {
    const int some = std::min(left, 1 + static_cast<int>(random() % 300));
    Play(some);
    left -= some;
  }
  EXPECT_EQ(heard, whole);
}

// It would be too fast or too slow. The right one is on its way.
TEST_F(SoundPlayerTest, WhatIsAtAnotherRateIsSilent) {
  Set({{Of(Ramp(100, 0.5f, 0.0f), 44100), 0, kTick}});
  Play(50);
  EXPECT_EQ(heard[0].back(), 0.0f);
}

TEST_F(SoundPlayerTest, WhatBeginsAfterTheEndOfItsFileIsSilent) {
  Set({{Of(Ramp(100, 0.5f, 0.0f)), 0, kTick, 1.0}, {Of(Ramp(0, 0.5f, 0.0f)), 0, kTick}});
  Play(5000);
  EXPECT_EQ(Jump(), 0.0f);
}

// The same as Hum, and nothing of it is read.
std::shared_ptr<const Recording> LongHum(int samples) {
  auto recording = std::make_shared<Recording>(kRate);
  recording->pieces =
      std::make_shared<LongSound>(samples, 1, [](std::int64_t first, juce::AudioBuffer<float>& to) {
        for (int i = 0; i < to.getNumSamples(); ++i)
          to.setSample(0, i,
                       0.5f * static_cast<float>(std::cos(static_cast<double>(first + i) * 0.01)));
        return true;
      });
  return recording;
}
constexpr int kPiece = LongSound::kPiece;

TEST_F(SoundPlayerTest, OneInPiecesIsHeardAsOneThatIsWhole) {
  const auto hum = LongHum(3 * kPiece);
  for (const int i : {0, 1, 2}) hum->pieces->Read(i);
  for (const bool repeats : {false, true}) {
    SCOPED_TRACE(repeats);
    std::array<std::vector<float>, 2> both;
    for (const auto& each : {hum, Hum(3 * kPiece)}) {
      heard = {};
      player = {};
      place = 0;
      Set({{each, kTick, 8 * kTick, 0.1, repeats}});
      for (int i = 0; i < 400; ++i) Play(499);
      both[each == hum] = heard[1];
    }
    EXPECT_EQ(both[0], both[1]);
  }
}

// In blocks that end with a piece, and that don't.
TEST_F(SoundPlayerTest, WhatIsNotInMemoryIsSilentWithoutAClick) {
  for (const int block : {512, 500}) {
    SCOPED_TRACE(block);
    heard = {};
    player = {};
    place = 0;
    const auto hum = LongHum(4 * kPiece);
    hum->pieces->Read(0);
    hum->pieces->Read(2);
    Set({{hum, 0, 100 * kTick}, {Hum(4 * kPiece), 0, 100 * kTick}});  // One that goes on.
    std::vector<bool> whole;
    while (place < 4 * kPiece - 1000) {
      const auto from = heard[0].size();
      for (auto& side : heard) side.resize(from + static_cast<size_t>(block));
      const std::array to{heard[0].data() + from, heard[1].data() + from};
      whole.push_back(player.Play(*sounds, edit, place, by, true, to.data(), block));
      place += block;
    }
    EXPECT_LT(Jump(), 0.02f);
    const auto at = [&](int sample) { return heard[0][static_cast<size_t>(sample)]; };
    const auto hums = [](int sample) { return 0.5f * static_cast<float>(std::cos(sample * 0.01)); };
    for (const int sample : {1000, 2 * kPiece + 2000})
      EXPECT_NEAR(at(sample), 2 * hums(sample), 1e-5f);
    for (const int sample : {kPiece + 2000, 3 * kPiece + 2000})
      EXPECT_NEAR(at(sample), hums(sample), 1e-5f);
    const auto in = [&](int sample) { return whole[static_cast<size_t>(sample / block)]; };
    EXPECT_TRUE(in(1000) && in(2 * kPiece + 2000));
    EXPECT_FALSE(in(kPiece + 2000) || in(3 * kPiece + 2000));
  }
}

// Though what comes after that is there, as where a loop starts.
TEST_F(SoundPlayerTest, WhatEndsWhileItIsLackingEndsInSilence) {
  constexpr int kPieces = 375;  // Which are 256 beats.
  for (const int block : {512, 500}) {
    const auto hum = LongHum((kPieces + 1) * kPiece);
    hum->pieces->Read(kPieces);
    Set({{hum, 0, 256 * kTick}});
    heard = {};
    player = {};
    place = (kPieces - 1) * kPiece;
    while (place < kPieces * kPiece + 1000) Play(block);
    EXPECT_EQ(Jump(), 0.0f) << block;
  }
}

TEST_F(SoundPlayerTest, WhatComesLateComesInWithoutAClick) {
  const auto hum = LongHum(4 * kPiece);
  Set({{hum, 0, 100 * kTick}, {Hum(4 * kPiece), 0, 100 * kTick}});
  Play(5000);
  hum->pieces->Read(0);
  Play(5000);
  // But for the other, which starts with its file.
  heard[0].erase(heard[0].begin());
  EXPECT_LT(Jump(), 0.02f);
  EXPECT_NEAR(heard[0][9000], 2 * 0.5f * static_cast<float>(std::cos(9001 * 0.01)), 1e-5f);
}

TEST_F(SoundPlayerTest, NothingAllocates) {
  const auto hum = LongHum(4 * kPiece);
  hum->pieces->Read(0);
  Set({{Hum(kRate), 0, 2 * kTick, 0.1}, {Hum(kRate), 10, 20}, {hum, 0, 2 * kTick}});
  std::array<std::array<float, 512>, 2> audio{};
  const std::array to{audio[0].data(), audio[1].data()};
  EXPECT_EQ(audio::testing::AllocationsIn([&] {
              for (int i = 0; i < 50; ++i)
                player.Play(*sounds, edit, i % 7 * 512, by, i % 5 != 0, to.data(), 512);
            }),
            0);
}

}  // namespace
}  // namespace engine
