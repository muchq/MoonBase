#include "domains/media/libs/engine/sounds_ahead.h"

#include <gtest/gtest.h>

#include <memory>
#include <set>
#include <vector>

namespace engine {
namespace {

constexpr int kRate = 48000;
constexpr double kPieceSeconds = static_cast<double>(LongSound::kPiece) / kRate;

std::shared_ptr<const Recording> Long(std::int64_t pieces, std::int64_t round = 0) {
  auto sound = std::make_shared<Recording>(kRate);
  sound->round = round;
  sound->pieces = std::make_shared<LongSound>(pieces * LongSound::kPiece, 1,
                                              [](std::int64_t, juce::AudioBuffer<float>& to) {
                                                to.clear();
                                                return true;
                                              });
  return sound;
}
std::set<std::int64_t> Pieces(const std::vector<PlacedSound>& sounds, double from, double length) {
  std::vector<Ahead> all;
  AddAhead(sounds, TempoMap({{0, 120}}), from, length, all);
  std::set<std::int64_t> pieces;
  for (const auto& each : all) pieces.insert(each.piece);
  return pieces;
}
using Set = std::set<std::int64_t>;
constexpr Tick kSecond = 2 * kTicksPerBeat;

TEST(SoundsAheadTest, AreThosePiecesThatPlayThen) {
  const std::vector<PlacedSound> sounds{{Long(100), 10 * kSecond, 20 * kSecond, 5 * kPieceSeconds}};
  EXPECT_EQ(Pieces(sounds, 0, 9.9), Set{});
  EXPECT_EQ(Pieces(sounds, 9, 1 + 0.5 * kPieceSeconds), (Set{4, 5}));  // One sample of the 4th.
  EXPECT_EQ(Pieces(sounds, 10 + 2.5 * kPieceSeconds, kPieceSeconds), (Set{7, 8}));
  EXPECT_EQ(Pieces(sounds, 30, 10), Set{});
}

TEST(SoundsAheadTest, SayHowSoon) {
  std::vector<Ahead> all;
  AddAhead({{Long(100), 10 * kSecond, 20 * kSecond}}, TempoMap({{0, 120}}), 9.0, 2.0, all);
  ASSERT_EQ(all.size(), 3u);
  EXPECT_DOUBLE_EQ(all[0].wait, 1.0);
  EXPECT_NEAR(all[2].wait, 1.0 + 2 * kPieceSeconds, 1e-9);
}

TEST(SoundsAheadTest, TheSoonestIsFirst) {
  std::vector<Ahead> all;
  AddAhead({{Long(1), 2 * kSecond, kSecond}, {Long(1), 0, kSecond}, {Long(1), kSecond, kSecond}},
           TempoMap({{0, 120}}), 0, 4, all);
  ASSERT_EQ(all.size(), 3u);
  for (const size_t i : {0, 1, 2}) EXPECT_DOUBLE_EQ(all[i].wait, static_cast<double>(i));
}

TEST(SoundsAheadTest, StopAtTheEndOfTheFile) {
  EXPECT_EQ(Pieces({{Long(3), 0, 100 * kSecond}}, 0, 50), (Set{0, 1, 2}));
  EXPECT_EQ(Pieces({{Long(3), 0, 100 * kSecond}}, 40, 50), Set{});
}

TEST(SoundsAheadTest, GoRoundWithTheSound) {
  const std::vector<PlacedSound> sounds{{Long(10), 0, 1000 * kSecond, 0.0, true}};
  // Nine and a half pieces into the third round.
  EXPECT_EQ(Pieces(sounds, 29.5 * kPieceSeconds, kPieceSeconds), (Set{9, 0}));
  EXPECT_EQ(Pieces(sounds, 0, 900), (Set{0, 1, 2, 3, 4, 5, 6, 7, 8, 9}));
  // One whose rounds are a sample longer than what there is.
  const auto longer = Long(2, 2 * LongSound::kPiece + 1);
  EXPECT_EQ(Pieces({{longer, 0, 1000 * kSecond, 0.0, true}}, 0, 900), (Set{0, 1}));
}

TEST(SoundsAheadTest, KeepOnlyLetsGoOfTheRest) {
  const auto one = Long(4)->pieces, other = Long(4)->pieces;
  for (const int i : {0, 1, 2}) one->Read(i), other->Read(i);
  KeepOnly({{0, one, 1}, {0, one, 3}}, {one, other});
  EXPECT_FALSE(one->Has(0) || one->Has(2) || one->Has(3) || other->Has(1));
  EXPECT_TRUE(one->Has(1));
}

}  // namespace
}  // namespace engine
