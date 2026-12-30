#include <gtest/gtest.h>

#include <cstdlib>
#include <fstream>
#include <string>

// Other projects can take this library only if it brings nothing else of ours along.
TEST(IndependenceTest, NeedsNothingElseInThisRepo) {
  std::ifstream needs(std::getenv("NEEDS"));
  int count = 0;
  for (std::string label; std::getline(needs, label); ++count)
    EXPECT_TRUE(label.starts_with("//domains/media/libs/engine:")) << label;
  EXPECT_GT(count, 3);
}
