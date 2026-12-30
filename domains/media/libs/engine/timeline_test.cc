#include "domains/media/libs/engine/timeline.h"

#include <gtest/gtest.h>

#include <limits>

namespace engine {
namespace {

constexpr double kBeat = static_cast<double>(kTicksPerBeat);

double BpmAt(const TempoMap& map, Tick tick) {
  double bpm = 0;
  for (const auto& stretch : map.stretches())
    if (stretch.tick <= static_cast<double>(tick)) bpm = stretch.bpm;
  return bpm;
}

TEST(TempoMapTest, IsAt120UntilToldOtherwise) {
  const TempoMap map;
  EXPECT_DOUBLE_EQ(map.SecondsAt(4 * kBeat), 2.0);
  EXPECT_DOUBLE_EQ(map.TickAt(2.0), 4 * kBeat);
  EXPECT_EQ(BpmAt(map, 0), 120);
}

TEST(TempoMapTest, EachTempoLastsUntilTheNext) {
  const TempoMap map({{8 * kTicksPerBeat, 240}, {0, 60}, {4 * kTicksPerBeat, 120}});
  EXPECT_DOUBLE_EQ(map.SecondsAt(4 * kBeat), 4.0);
  EXPECT_DOUBLE_EQ(map.SecondsAt(8 * kBeat), 6.0);
  EXPECT_DOUBLE_EQ(map.SecondsAt(12 * kBeat), 7.0);
  EXPECT_EQ(BpmAt(map, 4 * kBeat - 1), 60);
  EXPECT_EQ(BpmAt(map, 4 * kBeat), 120);
  EXPECT_EQ(BpmAt(map, 100 * kBeat), 240);
  for (const double beat : {0.0, 1.5, 4.0, 6.25, 8.0, 100.0})
    EXPECT_NEAR(map.TickAt(map.SecondsAt(beat * kBeat)), beat * kBeat, 1e-6);
}

TEST(TempoMapTest, TheFirstCountsForWhatIsBeforeIt) {
  const TempoMap map({{4 * kTicksPerBeat, 60}});
  EXPECT_DOUBLE_EQ(map.SecondsAt(4 * kBeat), 4.0);
}

TEST(TempoMapTest, OfTwoAtOncePlaysTheLast) {
  const TempoMap map({{0, 60}, {kTicksPerBeat, 90}, {kTicksPerBeat, 240}});
  EXPECT_DOUBLE_EQ(map.SecondsAt(5 * kBeat), 2.0);
  EXPECT_EQ(BpmAt(map, kBeat), 240);
}

// From a file that was edited by hand, say.
TEST(TempoMapTest, NeverStandsStillOrRunsAway) {
  for (const double odd : {0.0, -5.0, 1e300, std::numeric_limits<double>::quiet_NaN()}) {
    const TempoMap map({{0, odd}, {-3, odd}});
    EXPECT_GT(map.SecondsAt(kBeat), 0.05) << odd;
    EXPECT_LT(map.SecondsAt(kBeat), 10.0) << odd;
  }
}

}  // namespace
}  // namespace engine
