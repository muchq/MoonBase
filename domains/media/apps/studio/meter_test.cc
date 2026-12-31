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

}  // namespace
}  // namespace studio
