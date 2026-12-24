#include "domains/games/libs/wordchain_race/table_serde.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <string>
#include <vector>

namespace wordchain_race {
namespace {

const Dictionary& Dict() {
  static const Dictionary d = Dictionary::FromLines("cold\ncord\ncard\nward\nwart\nwarm\n");
  return d;
}

const Puzzle kPuzzle{"cold", "warm", 5, "enable", {}};
constexpr int64_t kT0 = 1'000'000;

absl::StatusOr<Race> Play(Race race, int seat, const std::vector<std::string>& words) {
  for (const std::string& word : words) {
    auto next = race.play(seat, word, Dict(), kT0 + 500);
    if (!next.ok()) return next.status();
    race = *next;
  }
  return race;
}

// ann finishes, cy leaves, bob is caught by the clock.
Table Played() {
  Table table = *Table::open({"ann", "bob", "cy"}, kPuzzle, kT0, 60'000);
  table = *table.removePlayer(2);
  return *table.inRace([](const Race& race) -> absl::StatusOr<Race> {
    auto r = Play(race, 0, {"cord", "card", "ward", "wart", "warm"});
    if (!r.ok()) return r.status();
    r = Play(*r, 1, {"cord"});
    if (!r.ok()) return r.status();
    return r->expire(kT0 + 60'000);
  });
}

void ExpectSame(const Table& a, const Table& b) {
  EXPECT_EQ(a.race().puzzle(), b.race().puzzle());
  EXPECT_EQ(a.race().runners(), b.race().runners());
  EXPECT_EQ(a.race().startedMs(), b.race().startedMs());
  EXPECT_EQ(a.race().deadlineMs(), b.race().deadlineMs());
  EXPECT_EQ(a.race().ending(), b.race().ending());
  EXPECT_EQ(a.race().firstFinishWins(), b.race().firstFinishWins());
  EXPECT_EQ(a.scoreSheet(), b.scoreSheet());
  EXPECT_EQ(a.isOver(), b.isOver());
  EXPECT_EQ(a.endedByClose(), b.endedByClose());
  EXPECT_EQ(a.nextRace(), b.nextRace());
}

TEST(TableSerde, RoundTripsARaceInPlay) {
  Table table = *Table::open({"ann", "bob", "cy"}, kPuzzle, kT0, 60'000);
  auto back = deserializeTable(serializeTable(table));
  ASSERT_TRUE(back.ok()) << back.status();
  ExpectSame(*back, table);
}

TEST(TableSerde, RoundTripsAScoredRaceWithItsFinishesAndLeaver) {
  Table table = Played();
  auto back = deserializeTable(serializeTable(table));
  ASSERT_TRUE(back.ok()) << back.status();
  ExpectSame(*back, table);
  EXPECT_EQ(back->race().winners(), (std::vector<std::string>{"ann"}));
}

TEST(TableSerde, HeadsUpResultsAndRematchesKeepTheFirstFinishRule) {
  auto table = Table::open({"ann", "bob"}, kPuzzle, kT0, 60'000, 0, /*first_finish_wins=*/true);
  ASSERT_TRUE(table.ok());
  auto over = table->inRace([](const Race& race) {
    return Play(race, 0, {"cord", "card", "ward", "wart", "warm"});
  });
  ASSERT_TRUE(over.ok());
  EXPECT_EQ(over->race().ending(), Ending::kFinished);
  auto back = deserializeTable(serializeTable(*over));
  ASSERT_TRUE(back.ok()) << back.status();
  ExpectSame(*back, *over);
  // A heads-up rematch is asked for and agreed to, as the hub starts one.
  auto asked = back->wantNext(0, kPuzzle, kT0 + 60'000, 60'000);
  ASSERT_TRUE(asked.ok()) << asked.status();
  auto rematch = asked->wantNext(1, kPuzzle, kT0 + 61'000, 60'000);
  ASSERT_TRUE(rematch.ok()) << rematch.status();
  ASSERT_FALSE(rematch->race().isOver());
  EXPECT_TRUE(rematch->race().firstFinishWins());
}

TEST(TableSerde, RoundTripsATableClosedByLeave) {
  Table table = *Table::open({"ann", "bob"}, kPuzzle, kT0, 60'000)->removePlayer(0);
  auto back = deserializeTable(serializeTable(table));
  ASSERT_TRUE(back.ok()) << back.status();
  ExpectSame(*back, table);
  EXPECT_EQ(back->race().ending(), Ending::kLeave);
  EXPECT_TRUE(back->endedByClose());
}

TEST(TableSerde, RoundTripsAPracticeTable) {
  Table table = *Table::open({"ann"}, kPuzzle, kT0, 60'000);
  for (const Table& t : {table, *table.removePlayer(0)}) {
    auto back = deserializeTable(serializeTable(t));
    ASSERT_TRUE(back.ok()) << back.status();
    ExpectSame(*back, t);
    EXPECT_TRUE(back->practice());
  }
}

// A leave after the clock ended a race leaves every runner done; the row
// still reads back as the timeout it was.
TEST(TableSerde, ALeaveAfterATimeoutStillReadsBack) {
  Table table = Played();
  table = *table.removePlayer(1);
  ASSERT_EQ(table.race().ending(), Ending::kTimeout);
  auto back = deserializeTable(serializeTable(table));
  ASSERT_TRUE(back.ok()) << back.status();
  ExpectSame(*back, table);
}

TEST(TableSerde, ALeaveDownToOneAfterATimeoutStillReadsBack) {
  Table table = *Table::open({"ann", "bob"}, kPuzzle, kT0, 60'000);
  table = *table.inRace([](const Race& race) -> absl::StatusOr<Race> {
    auto r = Play(race, 0, {"cord", "card", "ward", "wart", "warm"});
    if (!r.ok()) return r.status();
    return r->expire(kT0 + 60'000);
  });
  table = *table.removePlayer(1);
  ASSERT_TRUE(table.isOver());
  auto back = deserializeTable(serializeTable(table));
  ASSERT_TRUE(back.ok()) << back.status();
  ExpectSame(*back, table);
}

TEST(TableSerde, RoundTripsThePuzzlesLadder) {
  Puzzle puzzle = kPuzzle;
  puzzle.ladder = {"cold", "cord", "card", "ward", "warm"};
  Table table = *Table::open({"ann"}, puzzle, kT0, 60'000);
  const nlohmann::json row = nlohmann::json::parse(serializeTable(table));
  EXPECT_EQ(row["puzzle"]["ladder"], nlohmann::json(puzzle.ladder));
  auto back = deserializeTable(row.dump());
  ASSERT_TRUE(back.ok()) << back.status();
  EXPECT_EQ(back->race().puzzle().ladder, puzzle.ladder);
}

// Rows stored before puzzles kept their ladder read back without one.
TEST(TableSerde, ReadsARowWithoutALadder) {
  const nlohmann::json row = nlohmann::json::parse(serializeTable(Played()));
  ASSERT_FALSE(row["puzzle"].contains("ladder"));
  auto back = deserializeTable(row.dump());
  ASSERT_TRUE(back.ok()) << back.status();
  EXPECT_TRUE(back->race().puzzle().ladder.empty());
}

TEST(TableSerde, RefusesALadderThatIsNotAListOfWords) {
  nlohmann::json row = nlohmann::json::parse(serializeTable(Played()));
  row["puzzle"]["ladder"] = "cold";
  EXPECT_FALSE(deserializeTable(row.dump()).ok());
  row["puzzle"]["ladder"] = {"cold", 5};
  EXPECT_FALSE(deserializeTable(row.dump()).ok());
}

TEST(TableSerde, WritesTheDocumentedSchema) {
  const nlohmann::json expected = {
      {"v", 1},
      {"puzzle", {{"start", "cold"}, {"target", "warm"}, {"optimal", 5}, {"lexicon", "enable"}}},
      {"runners",
       {{{"id", "ann"},
         {"ladder", {"cord", "card", "ward", "wart", "warm"}},
         {"finishedMs", kT0 + 500},
         {"left", false}},
        {{"id", "bob"}, {"ladder", {"cord"}}, {"left", false}},
        {{"id", "cy"}, {"ladder", nlohmann::json::array()}, {"left", true}}}},
      {"startedMs", kT0},
      {"deadlineMs", kT0 + 60'000},
      {"ending", "timeout"},
      {"scoreSheet", {{{"winners", {"ann"}}, {"ending", "timeout"}}}},
      {"closed", false},
      {"endedByClose", false},
  };
  EXPECT_EQ(nlohmann::json::parse(serializeTable(Played())), expected);
  // A race in play writes no ending.
  EXPECT_FALSE(nlohmann::json::parse(serializeTable(*Table::open({"a", "b"}, kPuzzle, kT0, 1)))
                   .contains("ending"));
}

TEST(TableSerde, RefusesAnotherVersionMalformedJsonOrAnUnplayableRow) {
  EXPECT_FALSE(deserializeTable("not json").ok());
  nlohmann::json j = nlohmann::json::parse(serializeTable(Played()));
  j["v"] = 2;
  EXPECT_FALSE(deserializeTable(j.dump()).ok());
  j["v"] = 1;
  j["runners"][1]["ladder"] = {"warm"};
  EXPECT_FALSE(deserializeTable(j.dump()).ok());
  j = nlohmann::json::parse(serializeTable(Played()));
  j.erase("deadlineMs");
  EXPECT_FALSE(deserializeTable(j.dump()).ok());
  j = nlohmann::json::parse(serializeTable(Played()));
  j["ending"] = "nap";
  EXPECT_FALSE(deserializeTable(j.dump()).ok());
  j = nlohmann::json::parse(serializeTable(Played()));
  j["puzzle"]["optimal"] = 4294967301LL;  // wraps to 5 as an int
  EXPECT_FALSE(deserializeTable(j.dump()).ok());
}

Table Asked() {
  Table table = *Table::open({"ann", "bob", "cy"}, kPuzzle, kT0, 60'000);
  table = *table.inRace([](const Race& race) { return race.expire(kT0 + 60'000); });
  const Puzzle next{"cord", "warm", 4, "enable", {"cord", "card", "ward", "warm"}};
  table = *table.wantNext(0, next, kT0 + 70'000, 90'000);
  return *table.declineNext(1, kT0 + 70'000);
}

TEST(TableSerde, RoundTripsAnInvitationAndTheRaceItStarts) {
  const Table asked = Asked();
  ASSERT_TRUE(asked.nextRace().has_value());
  auto back = deserializeTable(serializeTable(asked));
  ASSERT_TRUE(back.ok()) << back.status();
  ExpectSame(*back, asked);

  const Table racing = *back->wantNext(2, kPuzzle, kT0 + 71'000, 60'000);
  ASSERT_TRUE(racing.race().runners()[1].sitting_out);
  back = deserializeTable(serializeTable(racing));
  ASSERT_TRUE(back.ok()) << back.status();
  ExpectSame(*back, racing);
}

TEST(TableSerde, WritesTheDocumentedInvitation) {
  const nlohmann::json expected = {
      {"puzzle",
       {{"start", "cord"},
        {"target", "warm"},
        {"optimal", 4},
        {"lexicon", "enable"},
        {"ladder", {"cord", "card", "ward", "warm"}}}},
      {"durationMs", 90'000},
      {"expiresMs", kT0 + 70'000 + kNextRaceWaitMs},
      {"askedBy", "ann"},
      {"in", {"ann"}},
      {"out", {"bob"}},
  };
  EXPECT_EQ(nlohmann::json::parse(serializeTable(Asked()))["nextRace"], expected);
}

TEST(TableSerde, RefusesAnInvitationPlayCouldNotReach) {
  const nlohmann::json good = nlohmann::json::parse(serializeTable(Asked()));
  const auto refused = [&](const std::string& pointer, const nlohmann::json& value) {
    nlohmann::json j = good;
    j[nlohmann::json::json_pointer(pointer)] = value;
    return !deserializeTable(j.dump()).ok();
  };
  EXPECT_TRUE(refused("/nextRace", "soon"));
  EXPECT_TRUE(refused("/nextRace/puzzle", nullptr));
  EXPECT_TRUE(refused("/nextRace/durationMs", 0));
  EXPECT_TRUE(refused("/nextRace/askedBy", "bob"));  // declined
  EXPECT_TRUE(refused("/nextRace/in", {"ann", "zed"}));
  EXPECT_TRUE(refused("/nextRace/out", nlohmann::json::array({"ann"})));
  EXPECT_TRUE(refused("/nextRace/out", {"bob", "cy"}));  // all answered
  EXPECT_TRUE(refused("/runners/0/sittingOut", "yes"));

  // Only between races.
  nlohmann::json racing = nlohmann::json::parse(
      serializeTable(*Table::open({"ann", "bob", "cy"}, kPuzzle, kT0, 60'000)));
  racing["nextRace"] = good["nextRace"];
  EXPECT_FALSE(deserializeTable(racing.dump()).ok());
  // Nobody climbs while sitting out.
  racing.erase("nextRace");
  racing["runners"][0]["sittingOut"] = true;
  EXPECT_TRUE(deserializeTable(racing.dump()).ok());
  racing["runners"][0]["ladder"] = {"cord"};
  EXPECT_FALSE(deserializeTable(racing.dump()).ok());
}

}  // namespace
}  // namespace wordchain_race
