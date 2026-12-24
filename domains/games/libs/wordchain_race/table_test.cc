#include "domains/games/libs/wordchain_race/table.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "absl/status/status.h"

namespace wordchain_race {
namespace {

using Words = std::vector<std::string>;

// From cold to warm: on par in 4 words, or 5 or 6 the long way round.
const Dictionary& Dict() {
  static const Dictionary d =
      Dictionary::FromLines("cold\ncord\ncard\nward\nwart\nwarm\nbold\nbord\nworm\nwore\n");
  return d;
}

const Puzzle kPuzzle{"cold", "warm", 5, "test", {}};
constexpr int64_t kT0 = 1'000'000;
constexpr int64_t kMinute = 60'000;

const Words kPar{"cord", "card", "ward", "warm"};
const Words kMid{"cord", "card", "ward", "wart", "warm"};
const Words kLong{"bold", "bord", "cord", "card", "ward", "warm"};

Race Open(Words players = {"ann", "bob"}) {
  return *Race::open(std::move(players), kPuzzle, kT0, 3 * kMinute);
}

Race Play(Race race, int seat, const Words& words, int64_t at = kT0 + 1000) {
  for (const std::string& word : words) {
    auto next = race.play(seat, word, Dict(), at);
    EXPECT_TRUE(next.ok()) << word << ": " << next.status();
    if (!next.ok()) return race;
    race = *next;
  }
  return race;
}

TEST(RaceOpen, NeedsOneToFourDistinctRunnersAndATime) {
  EXPECT_FALSE(Race::open({}, kPuzzle, kT0, kMinute).ok());
  EXPECT_TRUE(Race::open({"ann"}, kPuzzle, kT0, kMinute).ok());
  EXPECT_FALSE(Race::open({"a", "b", "c", "d", "e"}, kPuzzle, kT0, kMinute).ok());
  EXPECT_FALSE(Race::open({"ann", "ann"}, kPuzzle, kT0, kMinute).ok());
  EXPECT_FALSE(Race::open({"ann", "bob"}, kPuzzle, kT0, 0).ok());
  Race race = Open();
  EXPECT_EQ(race.deadlineMs(), kT0 + 3 * kMinute);
  EXPECT_FALSE(race.isOver());
  EXPECT_EQ(race.puzzle().lexicon, "test");
}

TEST(RaceOpen, TakesAPuzzleWithItsLadderOrWithout) {
  Puzzle with = kPuzzle;
  with.ladder = {"cold", "cord", "card", "ward", "warm"};
  EXPECT_TRUE(Race::open({"ann"}, with, kT0, kMinute).ok());
  EXPECT_TRUE(Race::open({"ann"}, kPuzzle, kT0, kMinute).ok());
}

TEST(RaceOpen, RefusesALadderThatIsNotThePuzzles) {
  for (const Words& ladder : {Words{"cold", "bold", "bord", "cord", "card", "ward", "warm"},  // a chain, past par
                              Words{"cord", "card", "ward", "wart", "warm"},  // not from the start
                              Words{"cold", "cord", "card", "ward", "wart"},  // not to the target
                              Words{"cold", "card", "cord", "ward", "warm"}}) {  // a broken rung
    Puzzle puzzle = kPuzzle;
    puzzle.ladder = ladder;
    EXPECT_FALSE(Race::open({"ann"}, puzzle, kT0, kMinute).ok()) << ladder[1];
  }
}

TEST(RacePlay, AcceptsADictionaryWordOneLetterFromTheLast) {
  Race race = Play(Open(), 0, {"cord", "card"});
  EXPECT_EQ(race.runners()[0].ladder, (Words{"cord", "card"}));
  EXPECT_TRUE(race.runners()[1].ladder.empty());
}

TEST(RacePlay, RefusesAWordNotInTheDictionary) {
  EXPECT_EQ(Open().play(0, "colt", Dict(), kT0).status().code(),
            absl::StatusCode::kInvalidArgument);
}

TEST(RacePlay, RefusesAWordNotOneLetterFromTheLast) {
  EXPECT_FALSE(Open().play(0, "card", Dict(), kT0).ok());
  EXPECT_FALSE(Open().play(0, "cold", Dict(), kT0).ok());
}

TEST(RacePlay, RefusesAWordTheLadderAlreadyHolds) {
  Race race = Play(Open(), 0, {"bold", "bord", "cord"});
  EXPECT_FALSE(race.play(0, "cold", Dict(), kT0).ok());
  race = Play(race, 0, {"card"});
  EXPECT_FALSE(race.play(0, "cord", Dict(), kT0).ok());
}

TEST(RacePlay, NormalizesCaseAndRefusesNonLetters) {
  Race race = Play(Open(), 0, {"CORD"});
  EXPECT_EQ(race.runners()[0].ladder, (Words{"cord"}));
  EXPECT_FALSE(race.play(0, "c0rd", Dict(), kT0).ok());
}

TEST(RacePlay, RefusesASeatOutOfRange) {
  EXPECT_FALSE(Open().play(2, "cord", Dict(), kT0).ok());
  EXPECT_FALSE(Open().play(-1, "cord", Dict(), kT0).ok());
}

TEST(RacePlay, ReachingTheTargetFinishesTheRunnerWhoThenCannotPlay) {
  Race race = Play(Open(), 0, kMid, kT0 + 5000);
  EXPECT_EQ(race.runners()[0].finished_ms, kT0 + 5000);
  EXPECT_FALSE(race.isOver());
  EXPECT_FALSE(race.play(0, "worm", Dict(), kT0 + 6000).ok());
  EXPECT_FALSE(race.retract(0, kT0 + 6000).ok());
}

TEST(RacePlay, RefusesOnceTheClockHasRun) {
  EXPECT_FALSE(Open().play(0, "cord", Dict(), kT0 + 3 * kMinute).ok());
}

TEST(RaceRetract, TakesBackTheLastWordOnly) {
  Race race = *Play(Open(), 0, {"cord", "card"}).retract(0, kT0);
  EXPECT_EQ(race.runners()[0].ladder, (Words{"cord"}));
  EXPECT_FALSE(Open().retract(0, kT0).ok());
}

TEST(RaceEnd, AFinishOnParEndsTheRaceAtOnce) {
  Race race = Play(Open({"ann", "bob", "cy"}), 1, kPar);
  EXPECT_TRUE(race.isOver());
  EXPECT_EQ(race.ending(), Ending::kFinished);
  EXPECT_EQ(race.winners(), (Words{"bob"}));
  EXPECT_FALSE(race.play(0, "cord", Dict(), kT0 + 2000).ok());
}

TEST(RaceEnd, HeadsUpFirstFinishWinsEvenWithTheOpponentOnPar) {
  auto opened = Race::open({"ann", "bob"}, kPuzzle, kT0, kMinute, 0, /*first_finish_wins=*/true);
  ASSERT_TRUE(opened.ok());
  Race race = Play(*opened, 1, {"cord", "card", "ward"});
  race = Play(race, 0, kLong, kT0 + 5000);
  EXPECT_EQ(race.ending(), Ending::kFinished);
  EXPECT_EQ(race.winners(), (Words{"ann"}));
  EXPECT_EQ(race.players(), (Words{"ann", "bob"}));
  EXPECT_EQ(race.runners()[1].ladder, (Words{"cord", "card", "ward"}));
  EXPECT_FALSE(race.play(1, "warm", Dict(), kT0 + 5000).ok());
  EXPECT_FALSE(race.retract(1, kT0 + 5000).ok());
}

TEST(RaceEnd, EndsWhenEveryoneFinishesFewestWordsWins) {
  Race race = Play(Open(), 0, kLong, kT0 + 1000);
  EXPECT_FALSE(race.isOver());
  race = Play(race, 1, kMid, kT0 + 9000);
  EXPECT_EQ(race.ending(), Ending::kFinished);
  EXPECT_EQ(race.winners(), (Words{"bob"}));
  EXPECT_EQ(race.standings(), (Words{"bob", "ann"}));
}

TEST(RaceEnd, EarlierFinishBreaksATie) {
  Race race = Play(Open(), 1, kMid, kT0 + 1000);
  race = Play(race, 0, kMid, kT0 + 2000);
  EXPECT_EQ(race.winners(), (Words{"bob"}));
}

TEST(RaceEnd, TheSameWordsAtTheSameMomentIsASharedWin) {
  Race race = Play(Open({"ann", "bob", "cy"}), 1, kMid, kT0 + 1000);
  race = Play(race, 0, kMid, kT0 + 1000);
  race = *race.leave(2);
  EXPECT_EQ(race.winners(), (Words{"ann", "bob"}));
  EXPECT_EQ(ScoreOf(race), (RaceScore{{"ann", "bob"}, Ending::kFinished}));
}

TEST(RaceEnd, TheSameWordsAMillisecondApartIsNot) {
  Race race = Play(Open({"ann", "bob", "cy"}), 1, kMid, kT0 + 1000);
  race = Play(race, 0, kMid, kT0 + 1001);
  race = *race.leave(2);
  EXPECT_EQ(race.winners(), (Words{"bob"}));
}

TEST(RaceEnd, ExpireRefusesBeforeTheDeadlineOrOnceOver) {
  EXPECT_FALSE(Open().expire(kT0 + 3 * kMinute - 1).ok());
  Race over = Play(Open(), 0, kPar);
  EXPECT_FALSE(over.timeUp(kT0 + 4 * kMinute));
  EXPECT_FALSE(over.expire(kT0 + 4 * kMinute).ok());
}

TEST(RaceEnd, OnTheClockFinishersBeatTheRestAndNobodyWinsIfNoneFinished) {
  Race race = Play(Open({"ann", "bob", "cy"}), 2, kMid);
  race = Play(race, 0, {"cord"});
  EXPECT_TRUE(race.timeUp(kT0 + 3 * kMinute));
  race = *race.expire(kT0 + 3 * kMinute);
  EXPECT_EQ(race.ending(), Ending::kTimeout);
  EXPECT_FALSE(race.timeUp(kT0 + 4 * kMinute));
  EXPECT_EQ(race.winners(), (Words{"cy"}));
  EXPECT_EQ(race.standings(), (Words{"cy", "ann", "bob"}));
  EXPECT_TRUE(Open().expire(kT0 + 3 * kMinute)->winners().empty());
}

TEST(RaceLeave, SeatsCountOnlyTheRunnersStillSeated) {
  Race race = *Open({"ann", "bob", "cy"}).leave(1);
  EXPECT_EQ(race.players(), (Words{"ann", "cy"}));
  EXPECT_EQ(race.playerIndex("cy"), 1);
  EXPECT_EQ(race.playerIndex("bob"), -1);
  race = Play(race, 1, {"cord"});
  ASSERT_EQ(race.runners().size(), 3U);
  EXPECT_EQ(race.runners()[2].ladder, (Words{"cord"}));
  EXPECT_TRUE(race.runners()[1].left);
  EXPECT_FALSE(race.leave(2).ok());
}

TEST(RaceLeave, ALeaverKeepsTheirFinishAndCanStillWin) {
  Race race = Play(Open({"ann", "bob", "cy"}), 0, kMid, kT0 + 1000);
  race = *race.leave(0);
  race = Play(race, 0, kLong, kT0 + 2000);
  race = Play(race, 1, kLong, kT0 + 3000);
  EXPECT_EQ(race.ending(), Ending::kFinished);
  EXPECT_EQ(race.winners(), (Words{"ann"}));
}

TEST(RaceLeave, TheLastUnfinishedRunnerLeavingEndsTheRace) {
  Race race = Play(Open({"ann", "bob", "cy"}), 0, kMid);
  race = Play(race, 2, kLong);
  race = *race.leave(1);
  EXPECT_EQ(race.ending(), Ending::kFinished);
  EXPECT_EQ(race.winners(), (Words{"ann"}));
}

TEST(RaceRestore, RefusesALadderThatIsNotAChainOrMisstatesItsFinish) {
  Race race = Play(Open(), 0, kMid, kT0 + 5000);
  auto runners = race.runners();
  EXPECT_TRUE(Race::restore(kPuzzle, runners, kT0, race.deadlineMs(), std::nullopt).ok());

  auto broken = runners;
  broken[0].ladder = {"card"};
  broken[0].finished_ms.reset();
  EXPECT_FALSE(Race::restore(kPuzzle, broken, kT0, race.deadlineMs(), std::nullopt).ok());

  auto unfinished = runners;
  unfinished[0].finished_ms.reset();
  EXPECT_FALSE(Race::restore(kPuzzle, unfinished, kT0, race.deadlineMs(), std::nullopt).ok());

  auto late = runners;
  late[0].finished_ms = race.deadlineMs() + 1;
  EXPECT_FALSE(Race::restore(kPuzzle, late, kT0, race.deadlineMs(), std::nullopt).ok());
}

TEST(RaceRestore, RefusesAnEndingPlayWouldHaveReachedOrMissed) {
  Race par = Play(Open(), 0, kPar);
  EXPECT_TRUE(Race::restore(kPuzzle, par.runners(), kT0, par.deadlineMs(), Ending::kFinished).ok());
  EXPECT_FALSE(Race::restore(kPuzzle, par.runners(), kT0, par.deadlineMs(), std::nullopt).ok());
  EXPECT_FALSE(Race::restore(kPuzzle, Open().runners(), kT0, par.deadlineMs(), Ending::kFinished)
                   .ok());
  EXPECT_TRUE(Race::restore(kPuzzle, Open().runners(), kT0, par.deadlineMs(), Ending::kTimeout)
                  .ok());
}

TEST(RaceRestore, AcceptsAFinishStampedBeforeTheStartOnAnotherClock) {
  Race race = Play(Open(), 0, kMid, kT0 - 5);
  EXPECT_TRUE(
      Race::restore(kPuzzle, race.runners(), kT0, race.deadlineMs(), std::nullopt).ok());
}

Table OpenTable(Words players = {"ann", "bob"}) {
  return *Table::open(std::move(players), kPuzzle, kT0, 3 * kMinute);
}

Table InRace(const Table& table, int seat, const Words& words) {
  auto next = table.inRace([&](const Race& race) { return Play(race, seat, words); });
  EXPECT_TRUE(next.ok()) << next.status();
  return next.ok() ? *next : table;
}

using Sheet = std::vector<RaceScore>;

TEST(Table, ScoresEachRaceAndStartsTheNextOnlyBetweenRaces) {
  Table table = OpenTable();
  EXPECT_FALSE(table.next(kPuzzle, kT0, kMinute).ok());
  table = InRace(table, 0, kMid);
  EXPECT_TRUE(table.scoreSheet().empty());
  table = InRace(table, 1, kLong);
  EXPECT_EQ(table.scoreSheet(), (Sheet{{{"ann"}, Ending::kFinished}}));
  EXPECT_FALSE(table.inRace([](const Race& race) { return race; }).ok());

  table = *table.next(kPuzzle, kT0 + kMinute, kMinute);
  EXPECT_FALSE(table.race().isOver());
  table = *table.inRace([](const Race& race) { return race.expire(kT0 + 2 * kMinute); });
  EXPECT_EQ(table.scoreSheet(),
            (Sheet{{{"ann"}, Ending::kFinished}, {{}, Ending::kTimeout}}));
}

TEST(Table, TheNextRaceSeatsOnlyThoseStillSeated) {
  Table table = InRace(OpenTable({"ann", "bob", "cy"}), 0, kPar);
  table = *table.removePlayer(1);
  table = *table.next(kPuzzle, kT0 + kMinute, kMinute);
  EXPECT_EQ(table.players(), (Words{"ann", "cy"}));
  EXPECT_EQ(table.race().runners().size(), 2U);
}

TEST(Table, ALeaveKeepsTheRaceWhileTwoRemain) {
  Table table = *OpenTable({"ann", "bob", "cy"}).removePlayer(1);
  EXPECT_FALSE(table.isOver());
  EXPECT_EQ(table.players(), (Words{"ann", "cy"}));
  EXPECT_FALSE(table.race().isOver());
}

TEST(Table, ALeaveThatEndsTheRaceScoresIt) {
  Table table = InRace(InRace(OpenTable({"ann", "bob", "cy"}), 0, kMid), 2, kLong);
  table = *table.removePlayer(1);
  EXPECT_FALSE(table.isOver());
  EXPECT_EQ(table.scoreSheet(), (Sheet{{{"ann"}, Ending::kFinished}}));
}

TEST(Table, ALeaveDownToOneCreditsAFinisherWhoStayed) {
  Table table = *InRace(OpenTable(), 0, kMid).removePlayer(1);
  EXPECT_TRUE(table.isOver());
  EXPECT_TRUE(table.endedByClose());
  EXPECT_EQ(table.scoreSheet(), (Sheet{{{"ann"}, Ending::kFinished}}));
}

TEST(Table, ALeaveDownToOneWithNobodyFinishedEndsByLeave) {
  Table table = *InRace(OpenTable(), 0, {"cord"}).removePlayer(1);
  EXPECT_TRUE(table.isOver());
  EXPECT_EQ(table.race().ending(), Ending::kLeave);
  EXPECT_EQ(table.scoreSheet(), (Sheet{{{}, Ending::kLeave}}));
  EXPECT_FALSE(table.removePlayer(0).ok());
}

TEST(Table, AClosedTableSaysWhetherTheCloseEndedARace) {
  EXPECT_TRUE(OpenTable().removePlayer(1)->endedByClose());
  Table between = *InRace(OpenTable(), 0, kPar).removePlayer(1);
  EXPECT_TRUE(between.isOver());
  EXPECT_FALSE(between.endedByClose());
  EXPECT_FALSE(OpenTable({"ann", "bob", "cy"}).removePlayer(1)->endedByClose());
}

TEST(Table, AFinishedRaceKeepsItsWinnerWhenTheyLeave) {
  Table table = InRace(InRace(OpenTable({"ann", "bob", "cy"}), 0, kMid), 1, kLong);
  table = InRace(table, 2, kLong);
  table = *table.removePlayer(0);
  EXPECT_EQ(table.race().winners(), (Words{"ann"}));
  EXPECT_EQ(table.scoreSheet().size(), 1U);
  EXPECT_TRUE(Table::restore(table.race(), table.scoreSheet(), false, false).ok());

  Table two = *InRace(InRace(OpenTable(), 0, kMid), 1, kLong).removePlayer(0);
  EXPECT_TRUE(two.isOver());
  EXPECT_EQ(two.race().winners(), (Words{"ann"}));
  EXPECT_TRUE(Table::restore(two.race(), two.scoreSheet(), true, false).ok());
}

TEST(TableRestore, RefusesAFinishedRaceTheSheetDoesNotEndWith) {
  Table table = InRace(InRace(OpenTable(), 0, kMid), 1, kMid);
  EXPECT_TRUE(Table::restore(table.race(), table.scoreSheet(), false, false).ok());
  EXPECT_FALSE(Table::restore(table.race(), {}, false, false).ok());
  EXPECT_FALSE(Table::restore(table.race(), {{{"bob"}, Ending::kFinished}}, false, false).ok());
  EXPECT_FALSE(Table::restore(table.race(), {{{"ann"}, Ending::kTimeout}}, false, false).ok());
}

TEST(TableRestore, RefusesSeatsThatDisagreeWithBeingClosed) {
  Table closed = *OpenTable().removePlayer(1);
  EXPECT_TRUE(Table::restore(closed.race(), closed.scoreSheet(), true, true).ok());
  EXPECT_FALSE(Table::restore(closed.race(), closed.scoreSheet(), false, false).ok());
  Table done = InRace(OpenTable(), 0, kPar);
  EXPECT_FALSE(Table::restore(done.race(), done.scoreSheet(), true, false).ok());
  // Only a closed table's close ended a race.
  EXPECT_FALSE(Table::restore(done.race(), done.scoreSheet(), false, true).ok());
}

TEST(Practice, ATableOfOneIsPracticeAndRacesOnAlone) {
  Table table = OpenTable({"ann"});
  EXPECT_TRUE(table.practice());
  EXPECT_FALSE(table.isOver());
  table = InRace(table, 0, kMid);
  EXPECT_TRUE(table.race().isOver());
  EXPECT_FALSE(table.isOver());
  EXPECT_EQ(table.scoreSheet(), (Sheet{{{"ann"}, Ending::kFinished}}));
  table = *table.next(kPuzzle, kT0 + kMinute, kMinute);
  EXPECT_TRUE(table.practice());
  EXPECT_FALSE(table.race().isOver());
}

TEST(Practice, ATableOfTwoIsNotEvenOnceOneHasLeft) {
  EXPECT_FALSE(OpenTable().practice());
  Table left = *OpenTable({"ann", "bob", "cy"}).removePlayer(1);
  EXPECT_FALSE(left.practice());
  EXPECT_FALSE(left.removePlayer(0)->practice());
}

TEST(Practice, TheClockEndsAPracticeRace) {
  Table table =
      *OpenTable({"ann"}).inRace([](const Race& race) { return race.expire(kT0 + 3 * kMinute); });
  EXPECT_EQ(table.scoreSheet(), (Sheet{{{}, Ending::kTimeout}}));
  EXPECT_FALSE(table.isOver());
}

TEST(Practice, LeavingClosesThePracticeTable) {
  Table racing = *OpenTable({"ann"}).removePlayer(0);
  EXPECT_TRUE(racing.isOver());
  EXPECT_TRUE(racing.endedByClose());
  EXPECT_TRUE(racing.practice());
  Table between = *InRace(OpenTable({"ann"}), 0, kPar).removePlayer(0);
  EXPECT_TRUE(between.isOver());
  EXPECT_FALSE(between.endedByClose());
}

TEST(TableRestore, APracticeTableIsOpenWithItsOneSeatAndClosedWithout) {
  Table open = InRace(OpenTable({"ann"}), 0, {"cord"});
  EXPECT_TRUE(Table::restore(open.race(), open.scoreSheet(), false, false).ok());
  Table done = InRace(OpenTable({"ann"}), 0, kPar);
  EXPECT_FALSE(Table::restore(done.race(), done.scoreSheet(), true, false).ok());
  Table closed = *OpenTable({"ann"}).removePlayer(0);
  EXPECT_TRUE(Table::restore(closed.race(), closed.scoreSheet(), true, true).ok());
  EXPECT_FALSE(Table::restore(closed.race(), closed.scoreSheet(), false, false).ok());
}

}  // namespace
// A quick race opens with a countdown: it starts 3 s after it opens, and
// nothing is played before then, give or take the slack another
// instance's clock needs. Its clock runs from the start.
TEST(DelayedStart, AWordBeforeTheStartIsRefusedAndTheClockRunsFromTheStart) {
  const auto race = Race::open({"ann", "bob"}, kPuzzle, kT0, 3 * kMinute, /*start_delay_ms=*/3000);
  ASSERT_TRUE(race.ok());
  EXPECT_EQ(race->startedMs(), kT0 + 3000);
  EXPECT_EQ(race->deadlineMs(), kT0 + 3000 + 3 * kMinute);
  const int64_t early = kT0 + 3000 - kStartSlackMs - 1;
  EXPECT_EQ(race->play(0, "cord", Dict(), early).status(),
            absl::FailedPreconditionError("the race starts in a moment"));
  EXPECT_EQ(race->retract(0, kT0).status(),
            absl::FailedPreconditionError("the race starts in a moment"));
  EXPECT_TRUE(race->play(0, "cord", Dict(), kT0 + 3000 - kStartSlackMs).ok());
  EXPECT_TRUE(race->play(0, "cord", Dict(), kT0 + 3000).ok());
}

TEST(DelayedStart, NoDelayStartsAtOnceAsBefore) {
  const Race race = Open();
  EXPECT_EQ(race.startedMs(), kT0);
  EXPECT_TRUE(race.play(0, "cord", Dict(), kT0).ok());
}

TEST(DelayedStart, ATableAndItsNextRaceCountDownToo) {
  const auto table = Table::open({"ann", "bob"}, kPuzzle, kT0, 3 * kMinute, 3000);
  ASSERT_TRUE(table.ok());
  EXPECT_EQ(table->race().startedMs(), kT0 + 3000);
  auto over = table->inRace([](const Race& r) { return r.expire(kT0 + 3000 + 3 * kMinute); });
  ASSERT_TRUE(over.ok());
  const auto next = over->next(kPuzzle, kT0 + 10 * kMinute, 3 * kMinute, 3000);
  ASSERT_TRUE(next.ok());
  EXPECT_EQ(next->race().startedMs(), kT0 + 10 * kMinute + 3000);
}

// MARK: Agreeing to the next race

// A table whose race ann has won.
Table Between(Words players = {"ann", "bob"}) { return InRace(OpenTable(std::move(players)), 0, kPar); }

constexpr int64_t kAsked = kT0 + kMinute;

Table Want(const Table& table, int seat, int64_t at = kAsked) {
  auto after = table.wantNext(seat, kPuzzle, at, kMinute);
  EXPECT_TRUE(after.ok()) << after.status();
  return after.ok() ? *after : table;
}

Table Decline(const Table& table, int seat, int64_t at = kAsked) {
  auto after = table.declineNext(seat, at);
  EXPECT_TRUE(after.ok()) << after.status();
  return after.ok() ? *after : table;
}

TEST(NextRace, OnePlayerAskingKeepsTheResultAndStartsNothing) {
  const Table asked = Want(Between(), 0);
  EXPECT_TRUE(asked.race().isOver());
  ASSERT_TRUE(asked.nextRace().has_value());
  EXPECT_EQ(asked.nextRace()->asked_by, "ann");
  EXPECT_EQ(asked.nextRace()->in, (Words{"ann"}));
  EXPECT_EQ(asked.nextRace()->expires_ms, kAsked + kNextRaceWaitMs);
  // Asking twice is still one answer.
  EXPECT_EQ(Want(asked, 0, kAsked + 1).nextRace(), asked.nextRace());
}

TEST(NextRace, BothAgreeingStartsItOnACountdown) {
  const Table table = Want(Want(Between(), 0), 1, kAsked + 5000);
  EXPECT_FALSE(table.race().isOver());
  EXPECT_FALSE(table.nextRace().has_value());
  EXPECT_EQ(table.race().startedMs(), kAsked + 5000 + kNextRaceCountdownMs);
  EXPECT_EQ(table.race().deadlineMs(), table.race().startedMs() + kMinute);
}

TEST(NextRace, TheAskersPuzzleStands) {
  const Puzzle other{"bold", "cord", 3, "test", {}};
  auto agreed = Want(Between(), 0).wantNext(1, other, kAsked, 2 * kMinute);
  ASSERT_TRUE(agreed.ok()) << agreed.status();
  EXPECT_EQ(agreed->race().puzzle(), kPuzzle);
  EXPECT_EQ(agreed->race().deadlineMs() - agreed->race().startedMs(), kMinute);
}

TEST(NextRace, NotNowFromTheOnlyOtherPlayerEndsTheInvitation) {
  const Table table = Decline(Want(Between(), 0), 1);
  EXPECT_FALSE(table.nextRace().has_value());
  EXPECT_TRUE(table.race().isOver());
  EXPECT_FALSE(table.isOver());
}

TEST(NextRace, TheAskerCancelsItForEveryone) {
  const Table three = Want(Want(Between({"ann", "bob", "cy"}), 0), 1);
  ASSERT_TRUE(three.nextRace().has_value());
  EXPECT_FALSE(Decline(three, 0).nextRace().has_value());
}

TEST(NextRace, AnyoneLeavingEndsTheInvitation) {
  const Table asked = Want(Between({"ann", "bob", "cy"}), 0);
  for (int seat : {0, 1, 2}) {
    const Table left = *asked.removePlayer(seat);
    EXPECT_FALSE(left.nextRace().has_value()) << seat;
    EXPECT_TRUE(left.race().isOver()) << seat;
  }
}

TEST(NextRace, WaitsForEveryAnswerThenSitsOutWhoeverDeclined) {
  Table table = Want(Want(Between({"ann", "bob", "cy"}), 0), 1);
  EXPECT_TRUE(table.race().isOver());
  table = Decline(table, 2);
  ASSERT_FALSE(table.race().isOver());
  const std::vector<Runner>& runners = table.race().runners();
  ASSERT_EQ(runners.size(), 3u);
  EXPECT_FALSE(runners[0].sitting_out);
  EXPECT_FALSE(runners[1].sitting_out);
  EXPECT_TRUE(runners[2].sitting_out);
  // Still seated, but off the ladder.
  EXPECT_EQ(table.playerIndex("cy"), 2);
  EXPECT_FALSE(table.race().play(2, "cord", Dict(), kAsked + kMinute / 2).ok());
}

TEST(NextRace, AnAnswerCanChangeWhileTheInvitationStands) {
  Table table = Want(Between({"ann", "bob", "cy"}), 0);
  table = Decline(table, 1);
  EXPECT_EQ(table.nextRace()->out, (Words{"bob"}));
  table = Want(table, 1);
  EXPECT_EQ(table.nextRace()->in, (Words{"ann", "bob"}));
  EXPECT_TRUE(table.nextRace()->out.empty());
  table = Want(table, 2);
  for (const Runner& runner : table.race().runners()) EXPECT_FALSE(runner.sitting_out);
}

TEST(NextRace, SilenceCountsAsNotNow) {
  const int64_t due = kAsked + kNextRaceWaitMs;
  const Table alone = Want(Between(), 0);
  EXPECT_FALSE(alone.nextRaceDue(due - 1));
  EXPECT_FALSE(alone.settleNext(due - 1).ok());
  EXPECT_TRUE(alone.nextRaceDue(due));
  const Table dropped = *alone.settleNext(due);
  EXPECT_FALSE(dropped.nextRace().has_value());
  EXPECT_TRUE(dropped.race().isOver());
  EXPECT_FALSE(dropped.settleNext(due).ok());

  const Table two = *Want(Want(Between({"ann", "bob", "cy"}), 0), 1).settleNext(due);
  EXPECT_FALSE(two.race().isOver());
  EXPECT_TRUE(two.race().runners()[2].sitting_out);
  EXPECT_EQ(two.race().startedMs(), due + kNextRaceCountdownMs);
}

TEST(NextRace, AnAnswerPastTheDeadlineAsksAfresh) {
  const int64_t due = kAsked + kNextRaceWaitMs;
  const Table asked = Want(Want(Between(), 0), 1, due);
  EXPECT_TRUE(asked.race().isOver());
  EXPECT_EQ(asked.nextRace()->asked_by, "bob");
}

// A tap that lands once the invitation is due finds the table as the sweep
// would have left it.
TEST(NextRace, AnAnswerPastTheDeadlineFindsTheRaceTheSweepWouldStart) {
  const int64_t due = kAsked + kNextRaceWaitMs;
  const Table agreed = Want(Want(Between({"ann", "bob", "cy"}), 0), 1);
  for (const Table& late : {Want(agreed, 2, due), Want(agreed, 1, due), Decline(agreed, 2, due)}) {
    EXPECT_FALSE(late.race().isOver());
    EXPECT_FALSE(late.nextRace().has_value());
    EXPECT_TRUE(late.race().runners()[2].sitting_out);
    EXPECT_EQ(late.race().startedMs(), due + kNextRaceCountdownMs);
  }
}

TEST(NextRace, ANotNowPastTheDeadlineEndsTheInvitation) {
  const int64_t due = kAsked + kNextRaceWaitMs;
  const Table late = Decline(Want(Between({"ann", "bob", "cy"}), 0), 1, due);
  EXPECT_TRUE(late.race().isOver());
  EXPECT_FALSE(late.nextRace().has_value());
}

TEST(NextRace, IsOnlyAskedBetweenRacesAndDeclinedWhileAsked) {
  EXPECT_FALSE(OpenTable().wantNext(0, kPuzzle, kAsked, kMinute).ok());
  EXPECT_FALSE(Between().declineNext(0, kAsked).ok());
  EXPECT_FALSE(Between().wantNext(2, kPuzzle, kAsked, kMinute).ok());
  EXPECT_FALSE(Want(Between(), 0).declineNext(2, kAsked).ok());
  EXPECT_FALSE(Between().removePlayer(1)->wantNext(0, kPuzzle, kAsked, kMinute).ok());
}

TEST(NextRace, ARunnerSittingOutHoldsNobodyUpAndIsBackForTheNext) {
  Table table = Decline(Want(Want(Between({"ann", "bob", "cy"}), 0), 1), 2);
  const int64_t playing = table.race().startedMs() + 1;
  table = *table.inRace([&](const Race& race) { return Play(race, 0, kMid, playing); });
  EXPECT_FALSE(table.race().isOver());
  table = *table.inRace([&](const Race& race) { return Play(race, 1, kLong, playing); });
  ASSERT_TRUE(table.race().isOver());
  EXPECT_EQ(table.scoreSheet().back().winners, (Words{"ann"}));

  table = Want(Want(Want(table, 0), 1), 2);
  EXPECT_FALSE(table.race().runners()[2].sitting_out);
}

TEST(NextRace, ARacerLeftWithOnlyASitterRacesOn) {
  Table table = Decline(Want(Want(Between({"ann", "bob", "cy"}), 0), 1), 2);
  table = *table.removePlayer(1);
  EXPECT_FALSE(table.isOver());
  EXPECT_FALSE(table.race().isOver());
}

}  // namespace wordchain_race
