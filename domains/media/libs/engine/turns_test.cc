#include "domains/media/libs/engine/turns.h"

#include <gtest/gtest.h>

namespace engine {
namespace {

constexpr bool kOpen = true;

class TurnsTest : public ::testing::Test {
 protected:
  // Takes hold of a knob, turns it and lets go.
  void Turn(int knob, double now) {
    turns.Begin(knob, now);
    turns.Change(Turns::kKnob, !kOpen, now);
    turns.End(now);
  }

  Turns turns;
};

TEST_F(TurnsTest, NothingIsNoTurn) { EXPECT_EQ(turns.Take(1000), 0); }

TEST_F(TurnsTest, ADragIsOneHoweverLong) {
  turns.Begin(1, 1000);
  turns.Change(Turns::kKnob, !kOpen, 1000);
  const int turn = turns.Take(1000);
  EXPECT_NE(turn, 0);
  for (int now = 2000; now < 20000; now += 3000) {
    turns.Change(Turns::kKnob, !kOpen, now);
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
  turns.Change(Turns::kKnob, !kOpen, 1000);
  const int turn = turns.Take(1000);
  turns.Begin(2, 2000);
  turns.Change(Turns::kKnob, !kOpen, 2000);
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
  turns.Change(Turns::kKnob, !kOpen, 1000);
  turns.Change(Turns::kOther, !kOpen, 1000);
  EXPECT_EQ(turns.Take(1000), 0);
}

// Many a preset, and many a knob too.
TEST_F(TurnsTest, WhatChangesInItsWindowIsThePlayersWithoutAHold) {
  turns.Change(Turns::kKnob, kOpen, 1000);
  const int turn = turns.Take(1000);
  EXPECT_NE(turn, 0);
  for (int now = 1300; now < 3000; now += 300) {
    turns.Change(Turns::kKnob, kOpen, now);
    EXPECT_EQ(turns.Take(now), turn) << now;
  }
  turns.Change(Turns::kKnob, kOpen, 9000);
  EXPECT_NE(turns.Take(9000), turn);
}

TEST_F(TurnsTest, AKnobSoonAfterAPresetIsAnother) {
  Turn(1, 1000);
  turns.Change(Turns::kOther, kOpen, 5000);
  const int turn = turns.Take(5000);
  Turn(1, 5001);
  EXPECT_NE(turns.Take(5001), turn);
}

// As one that is late otherwise from then on says with each notch.
TEST_F(TurnsTest, WhatItSaysOfItselfAfterAKnobIsOfThatOne) {
  Turn(1, 1000);
  const int turn = turns.Take(1000);
  for (int now = 1300; now < 3000; now += 300) {
    turns.Change(Turns::kOther, kOpen, now - 1);
    Turn(1, now);
    EXPECT_EQ(turns.Take(now), turn) << now;
  }
}

// Nor does a hold of its program, which a plug-in may take by itself, join it to one before.
TEST_F(TurnsTest, LettingGoOfWhatWasNotHeldIsNothing) {
  Turn(1, 1000);
  const int before = turns.Take(1000);
  turns.End(5000);
  turns.Change(Turns::kKnob, kOpen, 5000);
  EXPECT_NE(turns.Take(5000), before);
}

TEST_F(TurnsTest, WhatItSaysAgainOfAKnobThatWasLetGoOfIsOfThatOne) {
  Turn(1, 1000);
  const int turn = turns.Take(1000);
  turns.Change(Turns::kKnob, kOpen, 1100);
  Turn(1, 1200);
  EXPECT_EQ(turns.Take(1200), turn);
}

// Some say so as a curve moves them.
TEST_F(TurnsTest, WhatACurveMayHaveDoneIsNotThePlayersUnlessItIsHeld) {
  turns.Moved(1000);
  turns.Change(Turns::kOther, kOpen, 1000);
  EXPECT_EQ(turns.Take(1000), 0);
  turns.Moved(2000);
  turns.Begin(1, 2000);
  turns.Change(Turns::kOther, kOpen, 2000);
  EXPECT_NE(turns.Take(2000), 0);
}

// Such as most of a preset's.
TEST_F(TurnsTest, AKnobThatNoCurveMovesIsThePlayersAsOthersAreMoved) {
  turns.Moved(1000);
  turns.Change(Turns::kKnob, kOpen, 1000);
  turns.Change(Turns::kOther, kOpen, 1000);
  EXPECT_NE(turns.Take(1000), 0);
  EXPECT_NE(turns.Take(1100), 0);
  // That one is over.
  turns.Moved(3000);
  turns.Change(Turns::kOther, kOpen, 3000);
  EXPECT_EQ(turns.Take(3000), 0);
}

TEST_F(TurnsTest, ACurveThatMovedItLongAgoMakesNoDifference) {
  turns.Moved(1000);
  turns.Change(Turns::kOther, kOpen, 9000);
  EXPECT_NE(turns.Take(9000), 0);
}

// What it says as its settings are restored, or its window opens, and for a moment after.
TEST_F(TurnsTest, WhatItSaysAsItSettlesIsNotThePlayersUnlessItIsHeld) {
  Turn(1, 1000);
  turns.Settle(1000);
  EXPECT_EQ(turns.Take(1000), 0);
  turns.Change(Turns::kOther, kOpen, 1100);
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

// Its window may close while one is held, and some never let go.
TEST_F(TurnsTest, NothingIsHeldOnceItHasSettled) {
  turns.Begin(1, 1000);
  turns.Settle(1000);
  turns.Change(Turns::kKnob, !kOpen, 2000);
  EXPECT_EQ(turns.Take(2000), 0);
  Turn(1, 3000);
  const int turn = turns.Take(3000);
  Turn(2, 9000);
  EXPECT_NE(turns.Take(9000), turn);
}

}  // namespace
}  // namespace engine
