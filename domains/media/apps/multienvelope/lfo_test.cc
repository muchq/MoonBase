#include "domains/media/apps/multienvelope/lfo.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>
#include <vector>

#include "domains/media/libs/audio/dsp/smoothing.h"

namespace multienvelope {
namespace {

using audio::LfoRun;

constexpr float kRate = 1000.0f;
const float kSmoothing = audio::Approach(0.02f, 0.01f, kRate);
const Shape kRamp{{0.0f, 0.0f}, {1.0f, 1.0f}};
const Shape kStep{{0.0f, 0.0f}, {0.5f, 0.0f}, {0.5f, 1.0f}, {1.0f, 1.0f}};

std::vector<float> Swing(Lfo& lfo, Wave wave, int samples, float hz = 1.0f,
                         const Shape& custom = kRamp, LfoRun run = LfoRun::kFree) {
  std::vector<float> out;
  for (int i = 0; i < samples; ++i)
    out.push_back(lfo.Next(wave, custom, hz, kRate, kSmoothing, run));
  return out;
}

TEST(LfoTest, HasANameForEveryWave) {
  const std::pair<Wave, const char*> kNames[] = {
      {Wave::kSine, "Sine"},      {Wave::kTriangle, "Triangle"}, {Wave::kSquare, "Square"},
      {Wave::kSawUp, "Saw Up"},   {Wave::kSawDown, "Saw Down"},  {Wave::kRandom, "S & H"},
      {Wave::kSmooth, "Smooth"},  {Wave::kPerlin, "Perlin"},     {Wave::kWalk, "Walk"},
      {Wave::kCoin, "Coin Flip"}, {Wave::kChaos, "Chaos"},       {Wave::kCustom, "Custom"}};
  EXPECT_EQ(kWaves.size(), std::size(kNames));
  for (const auto& [wave, name] : kNames) EXPECT_STREQ(kWaves[static_cast<size_t>(wave)], name);
}

TEST(LfoTest, EveryWaveStaysInRangeAndMoves) {
  for (size_t wave = 0; wave < kWaves.size(); ++wave) {
    Lfo lfo(0);
    const auto out = Swing(lfo, static_cast<Wave>(wave), 20'000, 5.0f);
    const auto [low, high] = std::ranges::minmax_element(out);
    EXPECT_GE(*low, -1.0f) << kWaves[wave];
    EXPECT_LE(*high, 1.0f) << kWaves[wave];
    EXPECT_GT(*high - *low, 1.0f) << kWaves[wave];
  }
}

TEST(LfoTest, ASineStartsFromNothingGoingUp) {
  Lfo lfo(0);
  const auto out = Swing(lfo, Wave::kSine, 1000);
  EXPECT_NEAR(out[0], 0.0f, 0.01f);
  EXPECT_NEAR(out[249], 1.0f, 1e-4f);
  EXPECT_NEAR(out[499], 0.0f, 1e-4f);
  EXPECT_NEAR(out[749], -1.0f, 1e-4f);
}

// The rest are audio::Lfo's, to the sample.
TEST(LfoTest, TheSharedWavesAreTheSharedLfo) {
  const std::pair<Wave, audio::LfoShape> kShared[] = {
      {Wave::kTriangle, audio::LfoShape::kTriangle}, {Wave::kSquare, audio::LfoShape::kSquare},
      {Wave::kSawUp, audio::LfoShape::kSawUp},       {Wave::kSawDown, audio::LfoShape::kSawDown},
      {Wave::kRandom, audio::LfoShape::kRandom},     {Wave::kSmooth, audio::LfoShape::kSmooth},
      {Wave::kPerlin, audio::LfoShape::kPerlin},     {Wave::kWalk, audio::LfoShape::kWalk},
      {Wave::kCoin, audio::LfoShape::kCoin}};
  for (const auto& [wave, shape] : kShared) {
    Lfo ours(3);
    audio::Lfo theirs(3);
    for (const float sample : Swing(ours, wave, 5000, 7.0f))
      ASSERT_EQ(sample, theirs.Next(shape, 7.0f, kRate, kSmoothing))
          << kWaves[static_cast<size_t>(wave)];
  }
}

TEST(LfoTest, ACustomOnePlaysItsShapeFromBottomToTop) {
  Lfo lfo(0);
  const Shape tent{{0.0f, 0.5f}, {0.5f, 1.0f}, {1.0f, 0.5f}};
  const auto out = Swing(lfo, Wave::kCustom, 2000, 1.0f, tent);
  EXPECT_NEAR(out[249], 0.5f, 1e-3f);
  EXPECT_NEAR(out[499], 1.0f, 1e-3f);
  EXPECT_NEAR(out[1499], 1.0f, 1e-3f);  // And round again.
  const Shape low{{0.0f, 0.0f}, {1.0f, 0.0f}};
  Lfo flat(0);
  EXPECT_EQ(Swing(flat, Wave::kCustom, 100, 1.0f, low).back(), -1.0f);
}

TEST(LfoTest, AStepInACustomShapeIsRoundedOff) {
  Lfo lfo(0);
  const auto out = Swing(lfo, Wave::kCustom, 1000, 1.0f, kStep);
  float step = 0.0f;
  for (size_t i = 1; i < out.size(); ++i) step = std::max(step, std::abs(out[i] - out[i - 1]));
  EXPECT_LT(step, 0.5f);
  EXPECT_NEAR(out[400], -1.0f, 0.01f);
  EXPECT_NEAR(out[540], 1.0f, 0.02f);  // There 20 ms on, all but a hundredth.
}

TEST(LfoTest, ASlopeInACustomShapeIsLeftAlone) {
  Lfo lfo(0);
  const auto out = Swing(lfo, Wave::kCustom, 900, 1.0f, kRamp);
  for (int i = 0; i < 900; ++i)
    ASSERT_NEAR(out[i], 2.0f * static_cast<float>(i + 1) / 1000.0f - 1.0f, 1e-3f);
}

TEST(LfoTest, ChaosGoesRoundAboutOnceACycle) {
  Lfo lfo(0);
  const auto out = Swing(lfo, Wave::kChaos, 200'000, 5.0f);
  int turnings = 0;
  for (size_t i = 1; i + 1 < out.size(); ++i)
    turnings += (out[i] - out[i - 1]) * (out[i + 1] - out[i]) < 0.0f;
  // 200 seconds at 5 Hz, and two turnings each time round.
  EXPECT_GT(turnings, 1600);
  EXPECT_LT(turnings, 2400);
}

TEST(LfoTest, ANoteStartsChaosAgain) {
  Lfo lfo(0);
  const auto first = Swing(lfo, Wave::kChaos, 3000, 5.0f, kRamp, LfoRun::kNote);
  EXPECT_NE(Swing(lfo, Wave::kChaos, 3000, 5.0f, kRamp, LfoRun::kNote), first);
  lfo.Restart();
  const auto again = Swing(lfo, Wave::kChaos, 3000, 5.0f, kRamp, LfoRun::kNote);
  // Once it has eased over from where it was.
  for (size_t i = 100; i < first.size(); ++i) ASSERT_NEAR(again[i], first[i], 1e-4f) << i;
}

TEST(LfoTest, OnceStopsAfterACycleWhateverTheWave) {
  for (const Wave wave : {Wave::kSine, Wave::kChaos, Wave::kCustom, Wave::kSawUp}) {
    Lfo lfo(0);
    lfo.Restart();
    const auto out = Swing(lfo, wave, 3000, 1.0f, kRamp, LfoRun::kOnce);
    EXPECT_NE(out[500], out[900]) << kWaves[static_cast<size_t>(wave)];
    for (int i = 1100; i < 3000; ++i)
      ASSERT_EQ(out[i], out[1100]) << kWaves[static_cast<size_t>(wave)];
  }
}

TEST(LfoTest, FollowsTheSongWhereverItIs) {
  audio::Song song{.bpm = 120.0, .position = 8.25};
  const int quarter = 8;  // Of kNoteLengths.
  ASSERT_STREQ(audio::kNoteLengths[quarter].name, "1/4");
  for (const Wave wave : {Wave::kSine, Wave::kCustom}) {
    Lfo lfo(0);
    lfo.Follow(song, quarter);
    // A quarter of the way round, and half a second for each cycle whatever the rate says.
    const auto out = Swing(lfo, wave, 500, 0.1f);
    EXPECT_NEAR(lfo.phase(), 0.25f, 1e-3f);
    // A quarter of a second on, both are half way: the sine going down, the ramp going up.
    EXPECT_NEAR(out[124], 0.0f, 0.02f) << kWaves[static_cast<size_t>(wave)];
    EXPECT_EQ(out[130] < out[124], wave == Wave::kSine) << kWaves[static_cast<size_t>(wave)];
    EXPECT_NEAR(out[0], wave == Wave::kSine ? 1.0f : -0.5f, 0.02f)
        << kWaves[static_cast<size_t>(wave)];
  }
}

TEST(LfoTest, ARewindStartsChaosAgainWhereverItsCycleIs) {
  Lfo lfo(0);
  const auto first = Swing(lfo, Wave::kChaos, 3000, 5.0f);
  const float phase = lfo.phase();
  lfo.Rewind();
  EXPECT_EQ(lfo.phase(), phase);
  EXPECT_EQ(Swing(lfo, Wave::kChaos, 3000, 5.0f), first);
}

TEST(LfoTest, ARewindPutsACustomShapeStraightOnItsCurve) {
  Lfo lfo(0);
  Swing(lfo, Wave::kCustom, 510, 1.0f, kStep);  // Just over the step, and still rounding it.
  EXPECT_LT(lfo.Next(Wave::kCustom, kStep, 1.0f, kRate, kSmoothing), 0.9f);
  lfo.Rewind();
  EXPECT_EQ(lfo.Next(Wave::kCustom, kStep, 1.0f, kRate, kSmoothing), 1.0f);
}

// Wherever the song starts, a shared wave is as far into its last step as if it had played up
// to there.
TEST(LfoTest, ARewindLeavesASharedWaveWhereTheSongWouldHave) {
  const int quarter = 8;
  const auto play = [&](double from, int samples) {
    Lfo lfo(0);
    std::vector<float> out;
    for (int i = 0; i < samples; ++i) {
      if (i == 0) {
        lfo.Follow({.bpm = 120.0, .position = from}, quarter);
        lfo.Rewind();
      }
      out.push_back(lfo.Next(Wave::kSquare, kRamp, 1.0f, kRate, kSmoothing));
    }
    return out;
  };
  // Half a second to a cycle, so the square steps down 4.25 quarters in: 5 ms before the second
  // starts.
  const auto through = play(4.0, 200), late = play(4.26, 70);
  for (size_t i = 0; i < late.size(); ++i) ASSERT_NEAR(late[i], through[130 + i], 2e-3f) << i;
  EXPECT_GT(late[0], -0.9f);  // Still on its way down.
}

TEST(LfoTest, OnlySomeWavesRepeat) {
  for (const Wave wave :
       {Wave::kSine, Wave::kTriangle, Wave::kSquare, Wave::kSawUp, Wave::kSawDown, Wave::kCustom})
    EXPECT_TRUE(Repeats(wave)) << kWaves[static_cast<size_t>(wave)];
  for (const Wave wave :
       {Wave::kRandom, Wave::kSmooth, Wave::kPerlin, Wave::kWalk, Wave::kCoin, Wave::kChaos})
    EXPECT_FALSE(Repeats(wave)) << kWaves[static_cast<size_t>(wave)];
}

// Before any note, it is where a note would leave it.
TEST(LfoTest, OnceWaitsForANoteWhereACycleEnds) {
  for (const Wave wave : {Wave::kSawUp, Wave::kCustom, Wave::kSine, Wave::kChaos}) {
    const auto name = kWaves[static_cast<size_t>(wave)];
    Lfo lfo(0);
    const auto waiting = Swing(lfo, wave, 500, 1.0f, kRamp, LfoRun::kOnce);
    for (const float level : waiting) ASSERT_EQ(level, waiting[0]) << name;
    EXPECT_NEAR(lfo.phase(), 1.0f, 1e-4f) << name;
    lfo.Restart();
    const auto played = Swing(lfo, wave, 3000, 1.0f, kRamp, LfoRun::kOnce);
    EXPECT_NEAR(lfo.phase(), 1.0f, 1e-4f) << name;
    if (wave != Wave::kChaos) EXPECT_NEAR(played.back(), waiting[0], 1e-3f) << name;
  }
  Lfo saw(0);
  EXPECT_NEAR(Swing(saw, Wave::kSawUp, 1, 1.0f, kRamp, LfoRun::kOnce)[0], 1.0f, 1e-3f);
  Lfo ramp(0);
  EXPECT_NEAR(Swing(ramp, Wave::kCustom, 1, 1.0f, kRamp, LfoRun::kOnce)[0], 1.0f, 1e-3f);
}

// One that stops waiting starts from where it is.
TEST(LfoTest, OnceSetFreeRunsOn) {
  Lfo lfo(0);
  Swing(lfo, Wave::kSawUp, 100, 1.0f, kRamp, LfoRun::kOnce);
  const auto out = Swing(lfo, Wave::kSawUp, 500, 1.0f, kRamp, LfoRun::kFree);
  EXPECT_NEAR(lfo.phase(), 0.5f, 1e-3f);
  EXPECT_NEAR(out.back(), 0.0f, 0.01f);
}

// As the shared waves do: a note that starts a cycle from far off is eased into.
TEST(LfoTest, ANoteNeverMakesAStep) {
  for (const Wave wave : {Wave::kSine, Wave::kChaos, Wave::kSquare}) {
    const auto name = kWaves[static_cast<size_t>(wave)];
    Lfo fresh(0);
    const float start = Swing(fresh, wave, 1, 1.0f, kRamp, LfoRun::kNote)[0];
    Lfo lfo(0);
    float before = Swing(lfo, wave, 250, 1.0f, kRamp, LfoRun::kNote).back();
    // Chaos is wherever it is: wait until that is far from its start.
    for (int i = 0; i < 5000 && std::abs(before - start) <= 0.3f; ++i)
      before = Swing(lfo, wave, 1, 1.0f, kRamp, LfoRun::kNote)[0];
    ASSERT_GT(std::abs(before - start), 0.3f) << name;
    lfo.Restart();
    const auto after = Swing(lfo, wave, 100, 1.0f, kRamp, LfoRun::kNote);
    EXPECT_LT(std::abs(after[0] - before), 0.5f * std::abs(before - start)) << name;
    Lfo again(0);
    const auto plain = Swing(again, wave, 100, 1.0f, kRamp, LfoRun::kNote);
    if (wave != Wave::kSquare) EXPECT_NEAR(after[99], plain[99], 0.01f) << name << ", once eased";
  }
}
}  // namespace
}  // namespace multienvelope
