#include "domains/media/apps/multienvelope/sender.h"

#include <gtest/gtest.h>

#include <vector>

namespace multienvelope {
namespace {

using Changes = std::vector<Sender::Change>;

class SenderTest : public ::testing::Test {
 protected:
  SenderTest() { sender.Prepare(48000.0f); }

  // A block with every output at `level`.
  Changes Block(float level, int samples = 480) {
    sender.StartBlock(routes);
    Levels levels;
    levels.fill(level);
    for (int i = 0; i < samples; ++i) sender.Next(levels);
    return {sender.changes().begin(), sender.changes().end()};
  }

  Sender sender;
  std::array<Route, kOutputs> routes{};
};

TEST(ValueOfTest, AnEnvelopeCoversEveryValue) {
  EXPECT_EQ(ValueOf(0.0f, false), 0);
  EXPECT_EQ(ValueOf(0.5f, false), 64);
  EXPECT_EQ(ValueOf(1.0f, false), 127);
  EXPECT_EQ(ValueOf(-3.0f, false), 0);
  EXPECT_EQ(ValueOf(3.0f, false), 127);
}

TEST(ValueOfTest, AnLfoRestsInTheMiddle) {
  EXPECT_EQ(ValueOf(-1.0f, true), 0);
  EXPECT_EQ(ValueOf(0.0f, true), 64);
  EXPECT_EQ(ValueOf(1.0f, true), 127);
}

TEST_F(SenderTest, AnOutputWithNoControllerSendsNothing) { EXPECT_TRUE(Block(0.5f).empty()); }

TEST_F(SenderTest, SaysWhereItIsOnceAndThenOnlyWhatChanges) {
  routes[1] = {74};
  routes[5] = {1, true};
  EXPECT_EQ(Block(0.5f), (Changes{{0, 74, 64}, {0, 1, 95}}));
  EXPECT_TRUE(Block(0.5f).empty());
  EXPECT_TRUE(Block(0.501f).empty());  // The same value still.
  EXPECT_EQ(Block(0.25f).size(), 2u);
}

TEST_F(SenderTest, LooksEveryMillisecondWhateverTheBlocks) {
  routes[0] = {20};
  Block(0.0f, 40);
  // Eight samples more of the millisecond it has looked at already.
  sender.StartBlock(routes);
  Levels levels{};
  for (int i = 0; i < 200; ++i) {
    levels[0] = static_cast<float>(i) / 200.0f;
    sender.Next(levels);
  }
  const auto changes = sender.changes();
  ASSERT_EQ(changes.size(), 4u);
  for (size_t i = 0; i < changes.size(); ++i) {
    const int sample = 8 + 48 * static_cast<int>(i);
    EXPECT_EQ(changes[i], (Sender::Change{sample, 20, ValueOf(sample / 200.0f, false)}));
  }
}

TEST_F(SenderTest, AControllerSetSaysWhereItIsAtOnce) {
  routes[0] = {20};
  Block(0.5f);
  routes[0] = {21};
  EXPECT_EQ(Block(0.5f), (Changes{{0, 21, 64}}));
}

TEST_F(SenderTest, AResetSaysEverythingAgain) {
  routes[0] = {20};
  Block(0.5f);
  sender.Reset();
  EXPECT_EQ(Block(0.5f).size(), 1u);
}

TEST_F(SenderTest, WhatABlockHasNoRoomForGoesInTheNext) {
  for (size_t i = 0; i < kOutputs; ++i) routes[i] = {20 + static_cast<int>(i)};
  sender.StartBlock(routes);
  Levels levels{};
  // A new value for every output every millisecond, for 30 of them.
  for (int i = 0; i < 30 * 48; ++i) {
    levels.fill(static_cast<float>(i / 48) / 127.0f);
    sender.Next(levels);
  }
  EXPECT_EQ(sender.changes().size(), Sender::kMost);
  // The last two millisecond's worth didn't fit: 8 outputs a millisecond, 200 to a block.
  const auto late = Block(29.0f / 127.0f);
  ASSERT_EQ(late.size(), kOutputs);
  for (size_t i = 0; i < kOutputs; ++i)
    EXPECT_EQ(late[i], (Sender::Change{0, 20 + static_cast<int>(i), 29}));
}

TEST_F(SenderTest, TheMillisecondFollowsTheRate) {
  sender.Prepare(96000.0f);
  routes[0] = {20};
  sender.StartBlock(routes);
  Levels levels{};
  for (int i = 0; i < 960; ++i) {
    levels[0] = static_cast<float>(i) / 960.0f;
    sender.Next(levels);
  }
  EXPECT_EQ(sender.changes().size(), 10u);
}

}  // namespace
}  // namespace multienvelope
