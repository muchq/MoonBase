#include "domains/media/libs/engine/turns.h"

#include <gtest/gtest.h>

namespace engine {
namespace {

using Sign = Turns::Sign;

// In a window that is open, or with a knob that is held, unless it says otherwise.
class TurnsTest : public ::testing::Test {
 protected:
  // Takes hold of a knob, turns it and lets go.
  void Turn(int knob, double now) {
    turns.Begin(knob, now);
    turns.Change(Sign::kKnob, false, now);
    turns.End(now);
  }

  Turns turns;
};

TEST_F(TurnsTest, NothingIsNoTurn) { EXPECT_EQ(turns.Take(1000), 0); }

TEST_F(TurnsTest, ADragIsOneHoweverLong) {
  turns.Begin(1, 1000);
  turns.Change(Sign::kKnob, false, 1000);
  const int turn = turns.Take(1000);
  EXPECT_NE(turn, 0);
  for (int now = 2000; now < 20000; now += 3000) {
    turns.Change(Sign::kKnob, false, now);
    EXPECT_EQ(turns.Take(now), turn);
  }
  turns.End(20000);
}

TEST_F(TurnsTest, TheNextDragIsAnother) {
  Turn(1, 1000);
  const int turn = turns.Take(1000);
  Turn(1, 5000);
  EXPECT_NE(turns.Take(5000), turn);
}

TEST_F(TurnsTest, AnotherKnobIsAnotherHoweverSoon) {
  Turn(1, 1000);
  const int turn = turns.Take(1000);
  Turn(2, 1001);
  EXPECT_NE(turns.Take(1001), turn);
}

// A wheel takes hold of the knob and lets go for each step.
TEST_F(TurnsTest, TheSameKnobAgainAtOnceGoesOn) {
  Turn(1, 1000);
  const int turn = turns.Take(1000);
  for (int now = 1100; now < 3000; now += 300) {
    Turn(1, now);
    EXPECT_EQ(turns.Take(now), turn) << now;
  }
}

// As a pad has for its two directions.
TEST_F(TurnsTest, TwoKnobsHeldTogetherAreOne) {
  turns.Begin(1, 1000);
  turns.Change(Sign::kKnob, false, 1000);
  const int turn = turns.Take(1000);
  turns.Begin(2, 2000);
  turns.Change(Sign::kKnob, false, 2000);
  turns.End(2000);
  EXPECT_EQ(turns.Take(2000), turn);
  turns.End(3000);
}

// What it saves may change only after it has said so.
TEST_F(TurnsTest, IsStillTheSameTheSecondTimeItIsAskedForAndNotTheThird) {
  Turn(1, 1000);
  const int turn = turns.Take(1000);
  EXPECT_NE(turn, 0);
  EXPECT_EQ(turns.Take(4000), turn);
  EXPECT_EQ(turns.Take(4001), 0);
}

TEST_F(TurnsTest, AKnobThatIsHeldButNotTurnedIsNone) {
  turns.Begin(1, 1000);
  turns.End(1000);
  EXPECT_EQ(turns.Take(1000), 0);
}

TEST_F(TurnsTest, WhatChangesWithNobodyAtItIsNotThePlayers) {
  turns.Change(Sign::kKnob, false, 1000);
  turns.Change(Sign::kProgram, false, 1000);
  EXPECT_EQ(turns.Take(1000), 0);
}

// Many a preset, and many a knob too.
TEST_F(TurnsTest, WhatChangesInItsWindowIsThePlayersWithoutAHold) {
  turns.Change(Sign::kKnob, true, 1000);
  const int turn = turns.Take(1000);
  EXPECT_NE(turn, 0);
  for (int now = 1300; now < 3000; now += 300) {
    turns.Change(Sign::kKnob, true, now);
    EXPECT_EQ(turns.Take(now), turn) << now;
  }
  turns.Change(Sign::kKnob, true, 9000);
  EXPECT_NE(turns.Take(9000), turn);
}

TEST_F(TurnsTest, APresetIsNotOfTheKnobBeforeOrAfterHoweverSoon) {
  Turn(1, 1000);
  const int before = turns.Take(1000);
  turns.Change(Sign::kProgram, true, 1001);
  turns.Change(Sign::kKnob, true, 1002);
  const int turn = turns.Take(1002);
  EXPECT_NE(turn, before);
  Turn(1, 1003);
  EXPECT_NE(turns.Take(1003), turn);
}

// Nor does a hold of its program, which a plug-in may take by itself, join it to one before.
TEST_F(TurnsTest, LettingGoOfWhatWasNotHeldIsNothing) {
  Turn(1, 1000);
  const int before = turns.Take(1000);
  turns.End(5000);
  turns.Change(Sign::kKnob, true, 5000);
  EXPECT_NE(turns.Take(5000), before);
}

TEST_F(TurnsTest, WhatItSaysAgainOfAKnobThatWasLetGoOfIsOfThatOne) {
  Turn(1, 1000);
  const int turn = turns.Take(1000);
  turns.Change(Sign::kKnob, true, 1100);
  Turn(1, 1200);
  EXPECT_EQ(turns.Take(1200), turn);
}

// Some say so as a curve moves them.
TEST_F(TurnsTest, WhatACurveHasMovedIsNotThePlayersUnlessItIsHeldOrAPreset) {
  turns.Moved(1000);
  turns.Change(Sign::kKnob, true, 1000);
  EXPECT_EQ(turns.Take(1000), 0);
  turns.Moved(2000);
  Turn(1, 2000);
  EXPECT_NE(turns.Take(2000), 0);
  turns.Moved(5000);
  turns.Change(Sign::kProgram, true, 5000);
  EXPECT_NE(turns.Take(5000), 0);
}

TEST_F(TurnsTest, ACurveThatMovedItLongAgoMakesNoDifference) {
  turns.Moved(1000);
  turns.Change(Sign::kKnob, true, 9000);
  EXPECT_NE(turns.Take(9000), 0);
}

// What it says as its settings are restored, or its window opens, and for a moment after.
TEST_F(TurnsTest, WhatItSaysAsItSettlesIsNotThePlayersUnlessItIsHeld) {
  Turn(1, 1000);
  turns.Settle(1000);
  EXPECT_EQ(turns.Take(1000), 0);
  turns.Change(Sign::kProgram, true, 1100);
  EXPECT_EQ(turns.Take(1100), 0);
  Turn(1, 1200);
  EXPECT_NE(turns.Take(1200), 0);
}

TEST_F(TurnsTest, TheSameKnobAfterItHasSettledIsAnother) {
  Turn(1, 1000);
  const int turn = turns.Take(1000);
  turns.Settle(1000);
  Turn(1, 1001);
  EXPECT_NE(turns.Take(1001), turn);
}

}  // namespace
}  // namespace engine
