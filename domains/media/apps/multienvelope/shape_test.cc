#include "domains/media/apps/multienvelope/shape.h"

#include <gtest/gtest.h>

#include <cmath>
#include <limits>
#include <vector>

namespace multienvelope {
namespace {

TEST(BentTest, AStraightStretchIsALine) {
  EXPECT_FLOAT_EQ(Bent(0.2f, 0.8f, 0.0f, 0.0f), 0.2f);
  EXPECT_FLOAT_EQ(Bent(0.2f, 0.8f, 0.5f, 0.0f), 0.5f);
  EXPECT_FLOAT_EQ(Bent(0.2f, 0.8f, 1.0f, 0.0f), 0.8f);
}

TEST(BentTest, ABendKeepsTheEndsAndMovesTheMiddle) {
  for (const float bend : {-1.0f, -0.3f, 0.3f, 1.0f}) {
    EXPECT_FLOAT_EQ(Bent(0.0f, 1.0f, 0.0f, bend), 0.0f);
    EXPECT_FLOAT_EQ(Bent(0.0f, 1.0f, 1.0f, bend), 1.0f);
  }
  // Under 0 it moves most at first, which is how a sound dies away.
  EXPECT_GT(Bent(0.0f, 1.0f, 0.5f, -0.5f), 0.6f);
  EXPECT_LT(Bent(0.0f, 1.0f, 0.5f, 0.5f), 0.4f);
  EXPECT_LT(Bent(1.0f, 0.0f, 0.5f, -0.5f), 0.4f);
}

TEST(BentTest, ItOnlyEverGoesOneWay) {
  for (const float bend : {-1.0f, -0.5f, 0.0f, 0.5f, 1.0f}) {
    float last = 0.0f;
    for (int i = 1; i <= 100; ++i) {
      const float now = Bent(0.0f, 1.0f, static_cast<float>(i) / 100.0f, bend);
      EXPECT_GE(now, last) << bend << " at " << i;
      last = now;
    }
  }
}

TEST(BentTest, ATinyBendIsNearlyALine) {
  EXPECT_NEAR(Bent(0.0f, 1.0f, 0.5f, 1e-6f), 0.5f, 1e-4f);
  EXPECT_NEAR(Bent(0.0f, 1.0f, 0.5f, 0.01f), Bent(0.0f, 1.0f, 0.5f, 0.0f), 0.02f);
}

TEST(BentTest, AlongAtIsTheWayBack) {
  for (const float bend : {-1.0f, -0.4f, 0.0f, 0.4f, 1.0f})
    for (const float along : {0.0f, 0.1f, 0.5f, 0.9f, 1.0f}) {
      EXPECT_NEAR(AlongAt(0.0f, 1.0f, Bent(0.0f, 1.0f, along, bend), bend), along, 1e-3f) << bend;
      EXPECT_NEAR(AlongAt(0.9f, 0.3f, Bent(0.9f, 0.3f, along, bend), bend), along, 1e-3f) << bend;
    }
}

TEST(BentTest, ALevelItNeverReachesIsAtItsStart) {
  EXPECT_EQ(AlongAt(0.0f, 1.0f, 1.5f, 0.0f), 0.0f);
  EXPECT_EQ(AlongAt(0.0f, 1.0f, -0.5f, 0.3f), 0.0f);
  EXPECT_EQ(AlongAt(0.5f, 0.5f, 0.5f, 0.0f), 0.0f);  // Flat, so it is everywhere.
}

TEST(ShapeTest, StartsFlatAlongTheBottom) {
  const Shape shape;
  ASSERT_EQ(shape.size(), 2);
  EXPECT_EQ(shape[0], (Point{0.0f, 0.0f}));
  EXPECT_EQ(shape[1], (Point{1.0f, 0.0f}));
  EXPECT_EQ(shape.hold(), Shape::kNone);
  EXPECT_EQ(shape.At(0.4f), 0.0f);
}

TEST(ShapeTest, GoesThroughItsPoints) {
  const Shape shape{{0.0f, 0.0f}, {0.25f, 1.0f}, {0.5f, 0.5f}, {1.0f, 0.0f}};
  EXPECT_FLOAT_EQ(shape.At(0.0f), 0.0f);
  EXPECT_FLOAT_EQ(shape.At(0.125f), 0.5f);
  EXPECT_FLOAT_EQ(shape.At(0.25f), 1.0f);
  EXPECT_FLOAT_EQ(shape.At(0.375f), 0.75f);
  EXPECT_FLOAT_EQ(shape.At(0.75f), 0.25f);
  EXPECT_FLOAT_EQ(shape.At(1.0f), 0.0f);
}

TEST(ShapeTest, AStretchBendsByItsFirstPoint) {
  const Shape shape{{0.0f, 0.0f, -0.5f}, {1.0f, 1.0f}};
  EXPECT_FLOAT_EQ(shape.At(0.5f), Bent(0.0f, 1.0f, 0.5f, -0.5f));
}

TEST(ShapeTest, TwoPointsAtOnePlaceAreAStep) {
  const Shape shape{{0.0f, 0.2f}, {0.5f, 0.2f}, {0.5f, 0.9f}, {1.0f, 0.9f}};
  EXPECT_FLOAT_EQ(shape.At(0.499f), 0.2f);
  EXPECT_FLOAT_EQ(shape.At(0.5f), 0.9f);
}

TEST(ShapeTest, OutsideItIsItsEnds) {
  const Shape shape{{0.0f, 0.3f}, {1.0f, 0.7f}};
  EXPECT_FLOAT_EQ(shape.At(-2.0f), 0.3f);
  EXPECT_FLOAT_EQ(shape.At(2.0f), 0.7f);
  EXPECT_FLOAT_EQ(shape.At(std::numeric_limits<float>::quiet_NaN()), 0.3f);
}

// Whatever a file says, what is made of it can be played.
TEST(ShapeTest, AnyPointsMakeAShape) {
  constexpr float kNan = std::numeric_limits<float>::quiet_NaN();
  constexpr float kInfinity = std::numeric_limits<float>::infinity();
  const Shape shape({{0.4f, 2.0f, 9.0f}, {0.2f, -1.0f, -9.0f}, {kNan, kNan, kNan}, {-kInfinity, kInfinity}},
                    7);
  ASSERT_EQ(shape.size(), 4);
  EXPECT_EQ(shape[0], (Point{0.0f, 1.0f, 1.0f}));   // The first is at the start.
  EXPECT_EQ(shape[1], (Point{0.2f, 0.0f, -1.0f}));
  EXPECT_EQ(shape[2], (Point{0.2f, 0.0f, 0.0f}));   // Never back to the left.
  EXPECT_EQ(shape[3], (Point{1.0f, 1.0f, 0.0f}));   // The last is at the end.
  EXPECT_EQ(shape.hold(), Shape::kNone);
  for (float x = 0.0f; x <= 1.0f; x += 0.01f) EXPECT_TRUE(std::isfinite(shape.At(x)));
}

TEST(ShapeTest, OnePointOrNoneIsStillALine) {
  const Shape one{{0.3f, 0.6f}};
  ASSERT_EQ(one.size(), 2);
  EXPECT_EQ(one[0], (Point{0.0f, 0.6f}));
  EXPECT_EQ(one[1], (Point{1.0f, 0.6f}));
  EXPECT_EQ(Shape({}, 0), Shape());
}

TEST(ShapeTest, TooManyPointsKeepTheFirstOfThem) {
  std::vector<Point> many;
  for (int i = 0; i < 200; ++i) many.push_back({static_cast<float>(i) / 199.0f, 0.5f});
  const Shape shape(many, Shape::kNone);
  ASSERT_EQ(shape.size(), Shape::kMost);
  EXPECT_EQ(shape[Shape::kMost - 1].x, 1.0f);
}

TEST(ShapeTest, HoldsOnlyAtAPointInside) {
  const std::vector<Point> points{{0.0f, 0.0f}, {0.5f, 1.0f}, {1.0f, 0.0f}};
  EXPECT_EQ(Shape(points, 1).hold(), 1);
  for (const int end : {0, 2, -1, 3}) EXPECT_EQ(Shape(points, end).hold(), Shape::kNone) << end;
}

TEST(ShapeTest, APointIsAddedInItsPlace) {
  Shape shape{{0.0f, 0.0f}, {0.5f, 1.0f}, {1.0f, 0.0f}};
  EXPECT_EQ(shape.Add(0.75f, 0.25f), 2);
  EXPECT_EQ(shape.Add(0.1f, 0.9f), 1);
  ASSERT_EQ(shape.size(), 5);
  EXPECT_EQ(shape[1], (Point{0.1f, 0.9f}));
  EXPECT_EQ(shape[2], (Point{0.5f, 1.0f}));
  EXPECT_EQ(shape[3], (Point{0.75f, 0.25f}));
}

TEST(ShapeTest, APointAddedOutOfRangeIsMovedIn) {
  Shape shape;
  EXPECT_EQ(shape.Add(7.0f, -3.0f), 1);
  EXPECT_EQ(shape[1], (Point{1.0f, 0.0f}));
  EXPECT_EQ(shape[2], (Point{1.0f, 0.0f}));  // The end is still the end.
}

TEST(ShapeTest, AFullOneTakesNoMore) {
  Shape shape;
  for (int i = 2; i < Shape::kMost; ++i) EXPECT_NE(shape.Add(0.5f, 0.5f), Shape::kNone);
  const Shape full = shape;
  EXPECT_EQ(shape.Add(0.5f, 0.5f), Shape::kNone);
  EXPECT_EQ(shape, full);
}

TEST(ShapeTest, TheHoldStaysWithItsPointAsOthersComeAndGo) {
  Shape shape({{0.0f, 0.0f}, {0.5f, 1.0f}, {1.0f, 0.0f}}, 1);
  shape.Add(0.25f, 0.5f);
  EXPECT_EQ(shape.hold(), 2);
  shape.Add(0.75f, 0.5f);
  EXPECT_EQ(shape.hold(), 2);
  shape.Remove(1);
  EXPECT_EQ(shape.hold(), 1);
  shape.Remove(1);
  EXPECT_EQ(shape.hold(), Shape::kNone);
}

TEST(ShapeTest, APointMovesOnlyBetweenItsNeighbours) {
  Shape shape{{0.0f, 0.0f}, {0.3f, 1.0f}, {0.6f, 0.5f}, {1.0f, 0.0f}};
  shape.Move(1, 0.9f, 0.4f);
  EXPECT_EQ(shape[1], (Point{0.6f, 0.4f}));
  shape.Move(2, 0.1f, 2.0f);
  EXPECT_EQ(shape[2], (Point{0.6f, 1.0f}));
}

TEST(ShapeTest, AnEndMovesOnlyUpAndDown) {
  Shape shape;
  shape.Move(0, 0.5f, 0.7f);
  shape.Move(1, 0.5f, 0.2f);
  EXPECT_EQ(shape[0], (Point{0.0f, 0.7f}));
  EXPECT_EQ(shape[1], (Point{1.0f, 0.2f}));
}

TEST(ShapeTest, AnEndCannotBeRemovedOrHeld) {
  Shape shape{{0.0f, 0.0f}, {0.5f, 1.0f}, {1.0f, 0.0f}};
  const Shape before = shape;
  for (const int end : {0, 2, -1, 3}) {
    shape.Remove(end);
    shape.Hold(end);
    shape.Move(-1, 0.5f, 0.5f);
    shape.Bend(3, 0.5f);
  }
  EXPECT_EQ(shape, before);
}

TEST(ShapeTest, HoldingAPointTwiceLetsGo) {
  Shape shape{{0.0f, 0.0f}, {0.3f, 1.0f}, {0.6f, 0.5f}, {1.0f, 0.0f}};
  shape.Hold(1);
  EXPECT_EQ(shape.hold(), 1);
  shape.Hold(2);
  EXPECT_EQ(shape.hold(), 2);
  shape.Hold(2);
  EXPECT_EQ(shape.hold(), Shape::kNone);
}

TEST(ShapeTest, ABendStaysInRange) {
  Shape shape;
  shape.Bend(0, 5.0f);
  EXPECT_EQ(shape[0].bend, 1.0f);
  shape.Bend(0, -5.0f);
  EXPECT_EQ(shape[0].bend, -1.0f);
}

TEST(ShapeTest, ALineDrawnByHandKeepsToTheGrid) {
  Shape shape;
  shape.Draw(0.25f, 0.5f, 0.5f, 1.0f);
  // A point for each place from 8 to 16 of 32, and the ends.
  ASSERT_EQ(shape.size(), 11);
  EXPECT_EQ(shape[1], (Point{0.25f, 0.5f}));
  EXPECT_EQ(shape[9], (Point{0.5f, 1.0f}));
  EXPECT_FLOAT_EQ(shape.At(0.375f), 0.75f);
  EXPECT_FLOAT_EQ(shape.At(0.125f), 0.25f);  // Up to it from the start.
}

TEST(ShapeTest, DrawingBackwardsIsTheSameLine) {
  Shape forwards, backwards;
  forwards.Draw(0.25f, 0.5f, 0.5f, 1.0f);
  backwards.Draw(0.5f, 1.0f, 0.25f, 0.5f);
  EXPECT_EQ(forwards, backwards);
}

TEST(ShapeTest, DrawingGoesOverWhatWasThere) {
  Shape shape{{0.0f, 0.0f}, {0.3f, 1.0f, 0.7f}, {0.31f, 0.1f}, {0.9f, 0.6f}, {1.0f, 0.0f}};
  shape.Draw(0.25f, 0.5f, 0.5f, 0.5f);
  for (float x = 0.25f; x <= 0.5f; x += 0.01f) EXPECT_FLOAT_EQ(shape.At(x), 0.5f) << x;
  EXPECT_FLOAT_EQ(shape.At(0.9f), 0.6f);  // What is outside stays.
}

TEST(ShapeTest, DrawingInOnePlaceSetsThatPlace) {
  Shape shape;
  shape.Draw(0.5f, 0.8f, 0.51f, 0.8f);
  ASSERT_EQ(shape.size(), 3);
  EXPECT_EQ(shape[1], (Point{0.5f, 0.8f}));
}

TEST(ShapeTest, DrawingToAnEndMovesTheEnd) {
  Shape shape;
  shape.Draw(0.0f, 0.4f, 1.0f, 0.4f);
  ASSERT_EQ(shape.size(), Shape::kGrid + 1);
  EXPECT_EQ(shape[0], (Point{0.0f, 0.4f}));
  EXPECT_EQ(shape[Shape::kGrid], (Point{1.0f, 0.4f}));
}

TEST(ShapeTest, DrawingOverTheHoldLetsGo) {
  Shape shape({{0.0f, 0.0f}, {0.3f, 1.0f}, {0.8f, 0.5f}, {1.0f, 0.0f}}, 2);
  shape.Draw(0.0f, 0.5f, 0.5f, 0.5f);
  EXPECT_EQ(shape[shape.hold()], (Point{0.8f, 0.5f}));
  shape.Draw(0.5f, 0.5f, 1.0f, 0.5f);
  EXPECT_EQ(shape.hold(), Shape::kNone);
}

TEST(ShapeTest, DrawingOnAFullOneStillLeavesAShape) {
  Shape shape;
  // Off the grid, so that a line has to find room for points of its own.
  for (int i = 2; i < Shape::kMost; ++i) shape.Add(0.9f + 0.001f * static_cast<float>(i), 0.5f);
  shape.Draw(0.0f, 1.0f, 0.5f, 1.0f);
  EXPECT_LE(shape.size(), Shape::kMost);
  for (int i = 1; i < shape.size(); ++i) EXPECT_GE(shape[i].x, shape[i - 1].x);
  EXPECT_EQ(shape[shape.size() - 1].x, 1.0f);
}

}  // namespace
}  // namespace multienvelope
