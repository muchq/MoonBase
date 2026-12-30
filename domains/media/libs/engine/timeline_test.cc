#include "domains/media/libs/engine/timeline.h"

#include <gtest/gtest.h>

#include <limits>
#include <tuple>
#include <utility>
#include <vector>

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

// Where the next beats are, and which begin a bar.
std::vector<std::pair<Tick, bool>> Beats(const MeterMap& map, Tick from, int count) {
  std::vector<std::pair<Tick, bool>> beats;
  while (count-- > 0) {
    const auto [at, first] = map.Next(from);
    beats.emplace_back(at, first);
    from = at + 1;
  }
  return beats;
}
using AllBeats = std::vector<std::pair<Tick, bool>>;

TEST(MeterMapTest, CountsFourUntilToldOtherwise) {
  EXPECT_EQ(Beats(MeterMap(), 0, 5),
            (AllBeats{{0, true}, {960, false}, {1920, false}, {2880, false}, {3840, true}}));
  EXPECT_EQ(Beats(MeterMap(), -5, 1), (AllBeats{{0, true}}));
}

TEST(MeterMapTest, EachBeginsABarAndLastsUntilTheNext) {
  // One and a half bars of 3/8, then 2/2.
  const MeterMap map({{2160, 2, 2}, {0, 3, 8}});
  EXPECT_EQ(Beats(map, 481, 7), (AllBeats{{960, false},
                                          {1440, true},
                                          {1920, false},
                                          {2160, true},
                                          {4080, false},
                                          {6000, true},
                                          {7920, false}}));
}

TEST(MeterMapTest, TheFirstCountsForWhatIsBeforeItAndTheLastOfTwoWins) {
  EXPECT_EQ(Beats(MeterMap({{960, 4, 4}, {960, 2, 4}}), 960, 3),
            (AllBeats{{960, true}, {1920, false}, {2880, true}}));
  EXPECT_EQ(Beats(MeterMap({{960, 3, 4}}), 0, 4),
            (AllBeats{{0, true}, {960, true}, {1920, false}, {2880, false}}));
}

TEST(MeterMapTest, KnowsEachBarAndItsNumber) {
  const MeterMap map({{0, 3, 4}, {4000, 2, 4}, {4000 + 3 * 1920, 4, 4}});
  using Bar = std::tuple<Tick, Tick, int>;
  const auto at = [&](Tick tick) {
    const auto bar = map.BarAt(tick);
    return Bar{bar.start, bar.end, bar.number};
  };
  EXPECT_EQ(at(-5), Bar(0, 2880, 1));
  EXPECT_EQ(at(2879), Bar(0, 2880, 1));
  EXPECT_EQ(at(2880), Bar(2880, 4000, 2));  // Cut short.
  EXPECT_EQ(at(4000), Bar(4000, 5920, 3));
  EXPECT_EQ(at(9759), Bar(7840, 9760, 5));
  EXPECT_EQ(at(9760), Bar(9760, 13600, 6));
}

TEST(MeterMapTest, MovesOnWhateverItIsTold) {
  EXPECT_EQ(Beats(MeterMap({{0, 0, 0}}), 0, 2), (AllBeats{{0, true}, {3840, true}}));
  EXPECT_EQ(Beats(MeterMap({{0, -1, 1 << 30}}), 0, 2), (AllBeats{{0, true}, {60, true}}));
}

}  // namespace
}  // namespace engine
