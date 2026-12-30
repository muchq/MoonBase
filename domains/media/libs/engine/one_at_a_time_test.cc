#include "domains/media/libs/engine/one_at_a_time.h"

#include <gtest/gtest.h>

#include <string>

namespace engine {
namespace {

TEST(OneAtATimeTest, WhatArrivesInsideAnotherWaitsForItToEnd) {
  OneAtATime tasks;
  std::string said;
  tasks.Run([&] {
    said += "a";
    tasks.Run([&] {
      said += "c";
      tasks.Run([&] { said += "e"; });
      said += "d";
    });
    tasks.Run([&] { said += "f"; });
    EXPECT_TRUE(tasks.busy());
    said += "b";
  });
  EXPECT_EQ(said, "abcdfe");
  EXPECT_FALSE(tasks.busy());
  tasks.Run([&] { said += "g"; });
  EXPECT_EQ(said, "abcdfeg");
}

}  // namespace
}  // namespace engine
