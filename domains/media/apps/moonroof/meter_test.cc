#include "domains/media/apps/moonroof/meter.h"

#include <gtest/gtest.h>

#include <atomic>
#include <thread>

namespace moonroof {
namespace {

constexpr float kRate = 6000.0f;  // So that a moment is 100 frames.

TEST(MeterTest, StartsEmpty) {
  const Meter meter;
  EXPECT_EQ(meter.Read(), Meter::Moments{});
}

TEST(MeterTest, KeepsTheMostOfEachMoment) {
  Meter meter;
  meter.Prepare(kRate);
  for (int i = 0; i < 200; ++i)
    meter.Add({i == 30 ? 0.9f : 0.1f, i == 70 ? 5.0f : i == 130 ? 3.0f : 1.0f});
  const auto moments = meter.Read();
  EXPECT_EQ(moments[Meter::kShown - 3], Meter::Moment{});
  EXPECT_EQ(moments[Meter::kShown - 2], (Meter::Moment{0.9f, 5.0f}));
  EXPECT_EQ(moments[Meter::kShown - 1], (Meter::Moment{0.1f, 3.0f}));
}

TEST(MeterTest, AMomentShowsOnceItIsOver) {
  Meter meter;
  meter.Prepare(kRate);
  for (int i = 0; i < 99; ++i) meter.Add({1.0f, 1.0f});
  EXPECT_EQ(meter.Read(), Meter::Moments{});
  meter.Add({1.0f, 1.0f});
  EXPECT_NE(meter.Read(), Meter::Moments{});
}

TEST(MeterTest, ScrollsForGood) {
  Meter meter;
  meter.Prepare(kRate);
  for (int moment = 0; moment < 1000; ++moment)
    for (int i = 0; i < 100; ++i) meter.Add({static_cast<float>(moment), 0.0f});
  const auto moments = meter.Read();
  for (size_t i = 0; i < Meter::kShown; ++i)
    ASSERT_EQ(moments[i].level, static_cast<float>(1000 - Meter::kShown + i));
}

// For a sanitizer to watch.
TEST(MeterTest, ReadsWhileTheAudioThreadWrites) {
  Meter meter;
  meter.Prepare(kRate);
  std::atomic<bool> done{false};
  std::thread audio([&] {
    for (int i = 0; i < 1000000; ++i) meter.Add({0.5f, 2.0f});
    done = true;
  });
  while (!done)
    for (const auto& moment : meter.Read())
      ASSERT_TRUE(moment.reduction_db == 0.0f || moment.reduction_db == 2.0f);
  audio.join();
}

}  // namespace
}  // namespace moonroof
