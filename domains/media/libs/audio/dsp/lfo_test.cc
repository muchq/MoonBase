#include "domains/media/libs/audio/dsp/lfo.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/media/libs/audio/testing/signal.h"

namespace audio {
namespace {

constexpr float kRate = 48000.0f;

std::vector<LfoShape> From(LfoShape first) {
  std::vector<LfoShape> shapes;
  for (size_t i = static_cast<size_t>(first); i < kLfoShapes.size(); ++i)
    shapes.push_back(static_cast<LfoShape>(i));
  return shapes;
}
const std::vector<LfoShape> kAll = From(LfoShape::kTriangle);
const std::vector<LfoShape> kUnpredictable = From(LfoShape::kRandom);

class LfoTest : public ::testing::Test {
 protected:
  std::vector<float> Cycles(int count) {
    std::vector<float> out(static_cast<size_t>(count * kCycle));
    for (float& sample : out) sample = lfo.Next(shape, hz, kRate, 0.02f);
    return out;
  }

  static constexpr int kCycle = 24000;
  LfoShape shape = LfoShape::kTriangle;
  float hz = 2.0f;
  Lfo lfo;
};

TEST_F(LfoTest, EachShapeSwingsFullyBothWays) {
  const auto at = [&](LfoShape wanted) {
    shape = wanted;
    lfo = {};
    const auto out = Cycles(2);
    std::vector<float> points;  // Just into each quarter of the second cycle.
    for (int quarter = 0; quarter < 4; ++quarter)
      points.push_back(out[static_cast<size_t>(kCycle + quarter * kCycle / 4 + 600)]);
    return points;
  };
  const auto expect = [](const std::vector<float>& points, const std::vector<float>& wanted) {
    for (size_t i = 0; i < 4; ++i) EXPECT_NEAR(points[i], wanted[i], 0.001f) << i;
  };
  expect(at(LfoShape::kTriangle), {0.1f, 0.9f, -0.1f, -0.9f});
  expect(at(LfoShape::kSquare), {1.0f, 1.0f, -1.0f, -1.0f});
  expect(at(LfoShape::kSawUp), {-0.95f, -0.45f, 0.05f, 0.55f});
  expect(at(LfoShape::kSawDown), {0.95f, 0.45f, -0.05f, -0.55f});
}

TEST_F(LfoTest, RandomHoldsANewLevelEachCycle) {
  shape = LfoShape::kRandom;
  const auto out = Cycles(400);
  std::vector<float> levels;
  for (size_t cycle = 0; cycle < 400; ++cycle) {
    const auto start = out.begin() + static_cast<std::ptrdiff_t>(cycle * kCycle);
    levels.push_back(start[1000]);
    ASSERT_NEAR(start[kCycle - 2], levels.back(), 1e-4f) << cycle;
    ASSERT_LE(std::abs(levels.back()), 1.0f);
    if (cycle > 0) {
      ASSERT_NE(levels[cycle], levels[cycle - 1]);
    }
  }
  // Evenly spread, with no level hinting at the next.
  std::vector<int> bins(4);
  double together = 0;
  for (size_t i = 0; i < levels.size(); ++i) {
    ++bins[static_cast<size_t>(std::clamp((levels[i] + 1) * 2, 0.0f, 3.0f))];
    if (i > 0) together += static_cast<double>(levels[i] * levels[i - 1]);
  }
  for (int count : bins) EXPECT_NEAR(count, 100, 35);
  EXPECT_NEAR(together / 400, 0.0, 0.06);
}

// So a bounce comes out the same twice.
TEST_F(LfoTest, RandomIsTheSameEachTime) {
  for (LfoShape each : kUnpredictable) {
    shape = each;
    lfo = {};
    const auto first = Cycles(8);
    lfo = {};
    EXPECT_EQ(Cycles(8), first) << kLfoShapes[static_cast<size_t>(each)];
  }
}

// By itself and with a song, each uses its range, favours neither side and doesn't repeat.
TEST_F(LfoTest, WhateverIsRandomKeepsMovingBothWays) {
  hz = 48.0f;  // A cycle is 1000 samples.
  for (LfoShape each : kUnpredictable) {
    for (int length : {0, 14}) {
      const auto name = kLfoShapes[static_cast<size_t>(each)];
      shape = each;
      lfo = {};
      Song song;
      song.bpm = 720.0;
      lfo.Follow(song, length);  // Off, or 1/16.
      const int samples = 400 * 1000;
      double sum = 0.0, square = 0.0, again = 0.0;
      std::vector<float> out;
      for (int i = 0; i < samples; ++i) {
        out.push_back(lfo.Next(shape, hz, kRate, 0.2f));
        const auto now = static_cast<double>(out.back());
        sum += now;
        square += now * now;
        if (i >= 5000) again += now * static_cast<double>(out[static_cast<size_t>(i - 5000)]);
      }
      EXPECT_LE(testing::Peak(out), 1.0f) << name;
      EXPECT_GT(testing::Peak(out), 0.8f) << name;
      EXPECT_NEAR(sum / samples, 0.0, 0.1) << name;
      EXPECT_GT(std::sqrt(square / samples), 0.3) << name;
      EXPECT_LT(std::abs(again / square), 0.2) << name;
    }
  }
}

TEST_F(LfoTest, SmoothRandomAndPerlinNeverJump) {
  for (LfoShape each : {LfoShape::kSmooth, LfoShape::kPerlin}) {
    shape = each;
    lfo = {};
    std::vector<float> out(static_cast<size_t>(200 * kCycle));
    for (float& sample : out) sample = lfo.Next(shape, hz, kRate, 1.0f);
    // At most a few times as steep as a triangle.
    EXPECT_LT(testing::LargestStep(out), 4.0f * 4.0f / kCycle)
        << kLfoShapes[static_cast<size_t>(each)];
  }
}

// Which is also what tells them apart.
TEST_F(LfoTest, SmoothRandomPassesThroughTheLevelsThatRandomHolds) {
  shape = LfoShape::kRandom;
  const auto held = Cycles(20);
  shape = LfoShape::kSmooth;
  lfo = {};
  const auto smooth = Cycles(20);
  for (int cycle = 1; cycle < 20; ++cycle) {
    const auto at = static_cast<size_t>(cycle * kCycle);
    EXPECT_NEAR(smooth[at], held[at + 2000], 0.01f) << cycle;
  }
}

TEST_F(LfoTest, PerlinTurnsBetweenCyclesToo) {
  shape = LfoShape::kPerlin;
  const auto out = Cycles(200);
  int turns = 0;
  for (size_t i = 200; i + 100 < out.size(); i += 100)
    turns += (out[i] > out[i - 100]) != (out[i + 100] > out[i]);
  EXPECT_GT(turns, 250);
}

// One layer of the noise is, which would sound like a pulse.
TEST_F(LfoTest, PerlinIsNotBackAtZeroEachCycle) {
  shape = LfoShape::kPerlin;
  const auto out = Cycles(200);
  float sum = 0.0f;
  for (size_t cycle = 1; cycle < 200; ++cycle) sum += std::abs(out[cycle * kCycle]);
  EXPECT_GT(sum / 199.0f, 0.2f);
}

TEST_F(LfoTest, AWalkStaysNearerItsLastLevelThanChanceWould) {
  const auto step = [&](LfoShape wanted) {
    shape = wanted;
    lfo = {};
    const auto out = Cycles(400);
    float sum = 0.0f;
    for (size_t cycle = 1; cycle < 400; ++cycle)
      sum += std::abs(out[cycle * kCycle + 2000] - out[cycle * kCycle - 2000]);
    return sum / 399.0f;
  };
  EXPECT_LT(step(LfoShape::kWalk), 0.7f * step(LfoShape::kRandom));
  EXPECT_GT(step(LfoShape::kWalk), 0.1f);
}

TEST_F(LfoTest, ACoinIsAllOrNothing) {
  shape = LfoShape::kCoin;
  const auto out = Cycles(400);
  int up = 0;
  for (size_t cycle = 0; cycle < 400; ++cycle) {
    const float level = out[cycle * kCycle + 2000];
    EXPECT_NEAR(std::abs(level), 1.0f, 1e-4f);
    up += level > 0.0f;
  }
  EXPECT_NEAR(up, 200, 40);
}

TEST_F(LfoTest, NoShapeJumps) {
  hz = 20.0f;
  std::vector<float> out;
  for (int round = 0; round < 40; ++round) {
    for (LfoShape next : kAll) {
      shape = next;
      for (int i = 0; i < 1700; ++i) out.push_back(lfo.Next(shape, hz, kRate, 0.02f));
    }
  }
  EXPECT_LT(testing::LargestStep(out),
            0.05f);  // A fiftieth of the way, for the largest jump there is.
  EXPECT_LE(testing::Peak(out), 1.0f);
}

class SyncTest : public LfoTest {
 protected:
  // A length by its name.
  static int Named(const std::string& name) {
    for (size_t i = 0; i < kNoteLengths.size(); ++i)
      if (kNoteLengths[i].name == name) return static_cast<int>(i);
    ADD_FAILURE() << name;
    return 0;
  }
  // Plays the song on from `from`, the way a host does.
  std::vector<float> Play(int length, double from, int samples, int block = 512) {
    std::vector<float> out;
    for (int i = 0; i < samples; ++i) {
      if (i % block == 0) {
        song.position = from + i * song.bpm / 60.0 / static_cast<double>(kRate);
        lfo.Follow(song, length);
      }
      out.push_back(lfo.Next(shape, hz, kRate, 0.02f));
    }
    return out;
  }
  static void ExpectNear(const std::vector<float>& a, const std::vector<float>& b) {
    ASSERT_EQ(a.size(), b.size());
    for (size_t i = 0; i < a.size(); ++i) ASSERT_NEAR(a[i], b[i], 1e-3f) << i;
  }

  Song song;
};

TEST_F(SyncTest, EachLengthLastsAsLongAsItsNote) {
  const std::vector<std::pair<const char*, double>> quarters{
      {"4 bars", 16},          {"2 bars", 8},   {"1 bar", 4},
      {"1/2 dotted", 3},       {"1/2", 2},      {"1/2 triplet", 4.0 / 3},
      {"1/4 dotted", 1.5},     {"1/4", 1},      {"1/4 triplet", 2.0 / 3},
      {"1/8 dotted", 0.75},    {"1/8", 0.5},    {"1/8 triplet", 1.0 / 3},
      {"1/16 dotted", 0.375},  {"1/16", 0.25},  {"1/16 triplet", 0.5 / 3},
      {"1/32 dotted", 0.1875}, {"1/32", 0.125}, {"1/32 triplet", 0.25 / 3}};
  EXPECT_EQ(quarters.size() + 1, kNoteLengths.size());
  for (double bpm : {90.0, 174.0}) {
    for (const auto& [name, wanted] : quarters) {
      song.bpm = bpm;
      const double quarter = 60.0 / bpm * static_cast<double>(kRate);
      // Playing or not, a quarter of a cycle on it has moved by as much.
      for (bool plays : {false, true}) {
        lfo = {};
        song.position = plays ? std::optional(0.0) : std::nullopt;
        lfo.Follow(song, Named(name));
        const int samples = static_cast<int>(wanted * quarter / 4.0);
        for (int i = 0; i < samples; ++i) lfo.Next(shape, hz, kRate, 0.02f);
        EXPECT_NEAR(lfo.phase(), 0.25f, 0.002f) << name << bpm << plays;
      }
    }
  }
}

TEST_F(SyncTest, ABarIsAsLongAsTheSongSays) {
  song.bar = 3.0;
  Play(Named("1 bar"), 1.5, 1);
  EXPECT_NEAR(lfo.phase(), 0.5f, 1e-4f);
  Play(Named("1/4"), 1.5, 1);
  EXPECT_NEAR(lfo.phase(), 0.5f, 1e-4f);
}

TEST_F(SyncTest, OnlyThePositionSaysWhereItIs) {
  for (LfoShape each : kAll) {
    shape = each;
    lfo = {};
    const int beat = 24000;
    const auto whole = Play(Named("1/4 dotted"), 0.1, 8 * beat);
    // From the middle, after something else, and with other blocks.
    lfo = {};
    Play(Named("1/16"), 7.3, 5000, 100);
    Play(Named("1/4 dotted"), 2.1 - 0.05, 1200, 77);
    const auto rest = Play(Named("1/4 dotted"), 2.1, 6 * beat, 333);
    ExpectNear({whole.begin() + 2 * beat, whole.end()}, rest);
    // Round again, as in a loop.
    Play(Named("1/4 dotted"), 2.1 - 0.05, 1200);
    ExpectNear(Play(Named("1/4 dotted"), 2.1, 6 * beat), rest);
  }
}

TEST_F(SyncTest, RandomLevelsDifferFromCycleToCycle) {
  shape = LfoShape::kRandom;
  std::vector<float> levels;
  for (int cycle = -200; cycle < 200; ++cycle)
    levels.push_back(Play(Named("1/4"), cycle + 0.5, 1000).back());
  std::vector<int> bins(4);
  double together = 0;
  for (size_t i = 0; i < levels.size(); ++i) {
    ASSERT_LE(std::abs(levels[i]), 1.0f);
    ++bins[static_cast<size_t>(std::clamp((levels[i] + 1) * 2, 0.0f, 3.0f))];
    if (i > 0) together += static_cast<double>(levels[i] * levels[i - 1]);
  }
  for (int count : bins) EXPECT_NEAR(count, 100, 35);
  EXPECT_NEAR(together / 400, 0.0, 0.06);
}

TEST_F(SyncTest, CountsInFromBeforeTheSong) {
  Play(Named("1 bar"), -1.0, 1);
  EXPECT_NEAR(lfo.phase(), 0.75f, 1e-4f);
  lfo = {};
  EXPECT_NEAR(Play(Named("1 bar"), -1e-18, 100).back(), 0.004f, 0.001f);  // Rounds to a cycle.
}

TEST_F(SyncTest, KeepsGoingWhenTheSongStops) {
  Play(Named("1 bar"), 1.0, 12000);
  const float stopped = lfo.phase();
  song.position.reset();
  lfo.Follow(song, Named("1 bar"));
  lfo.Next(shape, hz, kRate, 0.02f);
  EXPECT_NEAR(lfo.phase(), stopped, 1e-3f);
  for (int i = 0; i < 24000; ++i) lfo.Next(shape, hz, kRate, 0.02f);
  EXPECT_NEAR(lfo.phase(), stopped + 0.25f, 1e-3f);
}

TEST_F(SyncTest, NothingTheHostDoesClicks) {
  std::vector<float> out;
  const auto play = [&](const char* length, double from) {
    const auto more = Play(Named(length), from, 5000);
    out.insert(out.end(), more.begin(), more.end());
  };
  for (LfoShape each : kAll) {
    shape = each;
    for (double from : {0.0, 0.7, 3.1, 0.3}) {  // Jumps about.
      song.bpm = 100.0;
      play("1/4", from);
      song.bpm = 174.0;
      play("1/4", from + 5000 / static_cast<double>(kRate) * 100.0 / 60.0);
      play("1 bar", from);
      play("Off", from);
    }
  }
  EXPECT_LT(testing::LargestStep(out), 0.05f);
  EXPECT_LE(testing::Peak(out), 1.0f);
}

// So a note sounds the same whether it starts from silence or over another.
TEST_F(SyncTest, SettlingIsWhereTheSongWouldHaveIt) {
  for (LfoShape each : kAll) {
    shape = each;
    for (const char* length : {"1 bar", "1/4", "1/8 dotted", "1/32 triplet"}) {
      for (double bpm : {120.0, 174.0, 999.0}) {
        song.bpm = bpm;
        // On the beat, just after it, half way, and either side of the song's start.
        for (double at : {4.0, 4.003, 4.5, 4.51, 0.0, -1.0, -0.999}) {
          const double quarter = 60.0 / bpm * static_cast<double>(kRate);
          lfo = {};
          const float heard = Play(Named(length), at - 24000 / quarter, 24001).back();
          lfo = {};
          Play(Named("1/2"), 7.3, 700);
          Play(Named(length), at, 1);
          EXPECT_NEAR(lfo.Settle(shape, kRate, 0.02f), heard, 0.05f)
              << static_cast<int>(shape) << " " << length << " " << bpm << " " << at;
        }
      }
    }
  }
}

TEST_F(SyncTest, TurningItOffGoesBackToTheRate) {
  Play(Named("1/16"), 0.0, 5000);
  Play(Named("Off"), 0.0, 1);
  const float before = lfo.phase();
  Play(Named("Off"), 0.0, kCycle / 4);
  EXPECT_NEAR(std::fmod(lfo.phase() - before + 1.0f, 1.0f), 0.25f, 1e-3f);
}

TEST_F(SyncTest, OffIsAsIfThereWereNoSong) {
  shape = LfoShape::kRandom;
  const auto alone = Cycles(8);
  lfo = {};
  EXPECT_EQ(Play(Named("Off"), 3.3, 8 * kCycle), alone);
}

// With a note's worth of time after each restart, and the shape that shows it best.
class RunTest : public LfoTest {
 protected:
  std::vector<float> Play(LfoRun run, int samples) {
    std::vector<float> out(static_cast<size_t>(samples));
    for (float& sample : out) sample = lfo.Next(shape, hz, kRate, 0.2f, run);
    return out;
  }
};

TEST_F(RunTest, ARestartStartsACycleWhereverItWas) {
  shape = LfoShape::kSawDown;
  Play(LfoRun::kNote, 3 * kCycle / 4);
  lfo.Restart();
  const auto out = Play(LfoRun::kNote, kCycle + 100);
  EXPECT_NEAR(out[100], 1.0f, 0.06f);
  EXPECT_NEAR(out[kCycle - 10], -1.0f, 0.02f);
  EXPECT_NEAR(out[kCycle + 99], 1.0f, 0.06f);  // And goes round again.
}

TEST_F(RunTest, OnceStaysWhereTheCycleEnds) {
  hz = 40.0f;
  constexpr int kShort = 1200;
  for (LfoShape each : kAll) {
    shape = each;
    lfo = {};
    lfo.Restart();
    const auto first = Play(LfoRun::kOnce, kShort);
    const auto after = Play(LfoRun::kOnce, 10 * kShort);
    const auto [least, most] = std::ranges::minmax(after);
    EXPECT_LT(most - least, 0.02f) << kLfoShapes[static_cast<size_t>(each)];
    EXPECT_NEAR(after.back(), first.back(), 0.02f) << kLfoShapes[static_cast<size_t>(each)];
  }
}

// For one that waits for its first note where the note will leave it.
TEST_F(RunTest, FinishedItIsWhereOnceLeavesIt) {
  hz = 40.0f;
  for (LfoShape each : {LfoShape::kTriangle, LfoShape::kSawUp, LfoShape::kSawDown}) {
    shape = each;
    lfo = {};
    lfo.Restart();
    const float left = Play(LfoRun::kOnce, 12'000).back();
    Lfo waiting;
    waiting.Finish();
    EXPECT_NEAR(waiting.phase(), 1.0f, 1e-6f);
    waiting.Next(shape, hz, kRate, 0.2f, LfoRun::kOnce);
    EXPECT_NEAR(waiting.Settle(shape, kRate, 0.2f, LfoRun::kOnce), left, 0.02f)
        << kLfoShapes[static_cast<size_t>(each)];
    EXPECT_NEAR(waiting.phase(), 1.0f, 1e-6f);
  }
}

TEST_F(RunTest, EachRestartDrawsAnotherLevel) {
  shape = LfoShape::kRandom;
  std::vector<float> levels;
  for (int note = 0; note < 20; ++note) {
    lfo.Restart();
    levels.push_back(Play(LfoRun::kNote, 200).back());
  }
  std::ranges::sort(levels);
  EXPECT_LT(levels.front(), -0.3f);
  EXPECT_GT(levels.back(), 0.3f);
  EXPECT_EQ(std::ranges::adjacent_find(levels), levels.end());
}

// The song still says how long a cycle is.
TEST_F(RunTest, ANoteOutranksWhereTheSongIs) {
  shape = LfoShape::kSawDown;
  for (double position : {0.0, 0.3, 7.6}) {
    Song song;
    song.position = position;
    lfo = {};
    lfo.Follow(song, 8, LfoRun::kNote);  // A quarter: half a second.
    Play(LfoRun::kNote, 5000);
    lfo.Restart();
    lfo.Follow(song, 8, LfoRun::kNote);
    const auto out = Play(LfoRun::kNote, 24000);
    EXPECT_NEAR(out[100], 1.0f, 0.03f) << position;
    EXPECT_NEAR(out[12000], 0.0f, 0.01f) << position;
  }
}

TEST_F(RunTest, AFirstNoteHasAllOfItsStart) {
  shape = LfoShape::kSawDown;
  Song song;
  song.position = 0.7;
  lfo.Follow(song, 8, LfoRun::kNote);
  Play(LfoRun::kNote, 1000);
  lfo.Restart();
  Play(LfoRun::kNote, 1);
  EXPECT_NEAR(lfo.Settle(shape, kRate, 0.001f, LfoRun::kNote), 1.0f, 0.01f);
}

}  // namespace
}  // namespace audio
