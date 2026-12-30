#include <gtest/gtest.h>

#include <string>

#include "domains/media/libs/audio/testing/allocations.h"
#include "domains/media/libs/engine/board.h"

namespace engine {
namespace {

TEST(BoardMemoryTest, LoadingOneAgainTakesNoMoreMemory) {
  const std::string path = "/a path that is too long to be kept in the string itself";
  { const Suspect first(1, path); }
  EXPECT_EQ(audio::testing::AllocationsIn([&] {
              for (int i = 2; i < 100; ++i) const Suspect again(i, path);
            }),
            0);
}

}  // namespace
}  // namespace engine
