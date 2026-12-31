#include "domains/media/libs/engine/curve.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <limits>
#include <vector>

namespace engine {
namespace {

constexpr Tick kBeat = kTicksPerBeat;
constexpr int kBeatSamples = 24000;  // At 120.

// What it is at each sample, as whoever goes from piece to piece has it.
std::vector<float> Walk(const Line& line, std::int64_t from, std::int64_t to,
                        const Samples& samples = {}) {
  std::vector<float> all;
  while (from < to) {
    const auto piece = line.At(from, samples);
    EXPECT_LE(piece.begin, from);
    EXPECT_GT(piece.end, from);
    if (piece.end <= from) break;
    for (; from < std::min(piece.end, to); ++from) all.push_back(piece.At(from));
  }
  return all;
}

TEST(LineTest, StaysBeforeItsFirstPointAndAfterItsLast) {
  const Line line({{kBeat, 0.25f}, {2 * kBeat, 0.75f}}, TempoMap());
  const auto all = Walk(line, 0, 3 * kBeatSamples);
  ASSERT_EQ(all.size(), 3u * kBeatSamples);
  EXPECT_EQ(all[0], 0.25f);
  EXPECT_EQ(all[kBeatSamples], 0.25f);
  EXPECT_NEAR(all[kBeatSamples * 3 / 2], 0.5f, 1e-6f);
  EXPECT_EQ(all[2 * kBeatSamples], 0.75f);
  EXPECT_EQ(all.back(), 0.75f);
  EXPECT_EQ(line.At(2 * kBeatSamples, {}).end, std::numeric_limits<std::int64_t>::max());
}

TEST(LineTest, TwoPointsAtOnceAreAStepOnItsSample) {
  const auto all = Walk(Line({{kBeat, 0.25f}, {kBeat, 1.0f}}, TempoMap()), 0, 2 * kBeatSamples);
  ASSERT_EQ(all.size(), 2u * kBeatSamples);
  EXPECT_EQ(all[kBeatSamples - 1], 0.25f);
  EXPECT_EQ(all[kBeatSamples], 1.0f);
}

TEST(LineTest, PointsCanBeInAnyOrder) {
  const auto all = Walk(Line({{kBeat, 1.0f}, {0, 0.0f}}, TempoMap()), 0, kBeatSamples + 1);
  ASSERT_EQ(all.size(), kBeatSamples + 1u);
  EXPECT_EQ(all[0], 0.0f);
  EXPECT_NEAR(all[kBeatSamples / 2], 0.5f, 1e-6f);
  EXPECT_EQ(all[kBeatSamples], 1.0f);
}

// It is straight on the timeline, so it is faster where the song is.
TEST(LineTest, KeepsToTheTempo) {
  const TempoMap tempo({{0, 120}, {kBeat, 240}});
  const auto all = Walk(Line({{0, 0.0f}, {2 * kBeat, 1.0f}}, tempo), 0, 2 * kBeatSamples);
  ASSERT_EQ(all.size(), 2u * kBeatSamples);
  EXPECT_NEAR(all[kBeatSamples / 2], 0.25f, 1e-5f);
  EXPECT_NEAR(all[kBeatSamples], 0.5f, 1e-5f);
  EXPECT_NEAR(all[kBeatSamples * 5 / 4], 0.75f, 1e-5f);
  EXPECT_EQ(all[kBeatSamples * 3 / 2], 1.0f);
}

// So an export has the samples that were heard.
TEST(LineTest, IsTheSameWhereverABlockBegins) {
  const Line line({{0, 0.1f}, {kBeat / 3, 0.9f}, {kBeat / 3, 0.2f}, {kBeat, 0.7f}}, TempoMap());
  const auto all = Walk(line, 0, kBeatSamples);
  for (const int from : {1, 63, 64, 65, 7999, 8000, 8001}) {
    const auto rest = Walk(line, from, kBeatSamples);
    EXPECT_TRUE(std::equal(rest.begin(), rest.end(), all.begin() + from, all.end())) << from;
  }
}

TEST(LineTest, OnlyWhatMovesHasShortPieces) {
  const Line line({{kBeat, 0.0f}, {2 * kBeat, 1.0f}}, TempoMap());
  EXPECT_EQ(line.At(0, {}).end, kBeatSamples);
  const auto piece = line.At(kBeatSamples + 1, {});
  EXPECT_LE(piece.end - piece.begin, Line::kStep);
}

// As after the loop has gone round.
TEST(LineTest, CountsFromAnyPlace) {
  const Line line({{0, 0.0f}, {2 * kBeat, 1.0f}}, TempoMap());
  const auto all = Walk(line, 0, kBeatSamples, {.origin = 0.5});
  ASSERT_EQ(all.size(), 1u * kBeatSamples);
  EXPECT_NEAR(all[0], 0.5f, 1e-5f);
  EXPECT_NEAR(all[kBeatSamples / 2], 0.75f, 1e-5f);
}

}  // namespace
}  // namespace engine
