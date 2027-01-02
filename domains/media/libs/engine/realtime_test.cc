#include <gtest/gtest.h>

#include <cstdlib>
#include <mutex>

#include "domains/media/libs/engine/nonblocking.h"

namespace {

void Lock() {
  static std::mutex mutex;
  const std::scoped_lock lock(mutex);
}

void Play() ENGINE_NONBLOCKING { Lock(); }

// Or every other test would pass under it whatever the engine did.
TEST(RealtimeTest, ALockWhereNothingMayWaitIsFound) {
#if __has_feature(realtime_sanitizer)
  EXPECT_DEATH(Play(), "unsafe-library-call");
#else
  ASSERT_EQ(std::getenv("EXPECT_RTSAN"), nullptr) << "--config=rtsan has stopped looking";
  Play();
  GTEST_SKIP() << "Only --config=rtsan looks";
#endif
}

TEST(RealtimeTest, ALockElsewhereIsFine) { Lock(); }

}  // namespace
