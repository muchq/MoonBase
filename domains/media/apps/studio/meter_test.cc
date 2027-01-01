#include "domains/media/apps/studio/meter.h"

#include <gtest/gtest.h>

#include <limits>

namespace studio {
namespace {

TEST(MeterTest, RisesAtOnceAndFallsToItsFootInAboutASecond) {
  Meter meter;
  EXPECT_FALSE(meter.Take(0.0f));
  EXPECT_EQ(meter.decibels(), Meter::kQuietest);
  EXPECT_TRUE(meter.Take(1.0f));
  EXPECT_EQ(meter.decibels(), 0.0f);
  EXPECT_FALSE(meter.Take(1.0f));
  int frames = 0;
  while (meter.Take(0.0f)) ++frames;
  EXPECT_NEAR(frames, 34, 1);  // Of 30 a second.
  EXPECT_EQ(meter.decibels(), Meter::kQuietest);
}

TEST(MeterTest, FallsWhateverAPluginMakes) {
  Meter meter;
  for (const float peak :
       {std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN(), 1e30f}) {
    static_cast<void>(meter.Take(peak));
    for (int i = 0; i < 60; ++i) static_cast<void>(meter.Take(0.0f));
    EXPECT_EQ(meter.decibels(), Meter::kQuietest) << peak;
  }
}

TEST(MeterTest, KeepsTheLoudestUntilItIsToForget) {
  Meter meter;
  EXPECT_EQ(meter.top(), Meter::kQuietest);
  static_cast<void>(meter.Take(1.0f));
  static_cast<void>(meter.Take(0.1f));
  EXPECT_EQ(meter.top(), 0.0f);
  static_cast<void>(meter.Take(8.0f));  // Over the top of the meter.
  EXPECT_NEAR(meter.top(), 18.06f, 0.01f);
  for (const float peak :
       {std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()})
    static_cast<void>(meter.Take(peak));
  EXPECT_LT(meter.top(), 100.0f);  // Which there is room to write.
  meter.Forget();
  EXPECT_EQ(meter.top(), Meter::kQuietest);
  static_cast<void>(meter.Take(0.5f));
  EXPECT_NEAR(meter.top(), -6.02f, 0.01f);
}

}  // namespace
}  // namespace studio
