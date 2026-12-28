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

TEST(MeterTest, KeepsTheExtremesOfEachMoment) {
  Meter meter;
  meter.Prepare(kRate);
  for (int i = 0; i < 200; ++i)
    meter.Add({i == 30 ? 0.9f : 0.1f, i == 70 ? 0.2f : i == 130 ? 0.3f : 0.8f});
  const auto moments = meter.Read();
  EXPECT_EQ(moments[Meter::kShown - 3], Meter::Moment{});
  EXPECT_EQ(moments[Meter::kShown - 2], (Meter::Moment{0.9f, 0.2f}));
  EXPECT_EQ(moments[Meter::kShown - 1], (Meter::Moment{0.1f, 0.3f}));
}

TEST(MeterTest, AMomentShowsOnceItIsOver) {
  Meter meter;
  meter.Prepare(kRate);
  for (int i = 0; i < 99; ++i) meter.Add({1.0f, 0.5f});
  EXPECT_EQ(meter.Read(), Meter::Moments{});
  meter.Add({1.0f, 0.5f});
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
    for (int i = 0; i < 1000000; ++i) meter.Add({0.5f, 0.25f});
    done = true;
  });
  while (!done)
    for (const auto& moment : meter.Read())
      ASSERT_TRUE(moment.gain == 1.0f || moment.gain == 0.25f);
  audio.join();
}

}  // namespace
}  // namespace moonroof
