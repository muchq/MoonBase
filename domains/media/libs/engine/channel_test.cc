#include "domains/media/libs/engine/channel.h"

#include <gtest/gtest.h>
#include <sys/socket.h>

#include <atomic>
#include <chrono>
#include <memory>
#include <string>
#include <thread>

namespace engine {
namespace {

class ChannelTest : public ::testing::Test {
 protected:
  ChannelTest() {
    int ends[2];
    EXPECT_EQ(socketpair(AF_UNIX, SOCK_STREAM, 0, ends), 0);
    raw = ends[0];
    one = std::make_unique<Channel>(ends[0]);
    two = std::make_unique<Channel>(ends[1]);
  }

  static juce::MemoryBlock Block(const std::string& text) { return {text.data(), text.size()}; }
  static std::string Text(const juce::MemoryBlock& block) {
    return {block.begin(), block.getSize()};
  }

  int raw;
  std::unique_ptr<Channel> one, two;
};

TEST_F(ChannelTest, KeepsMessagesApartAndInOrder) {
  one->Send(Block("first"));
  one->Send(Block(""));
  one->Send(Block("third"));
  const auto heard = two->Receive(1000);
  ASSERT_EQ(heard.size(), 3);
  EXPECT_EQ(Text(heard[0]), "first");
  EXPECT_EQ(Text(heard[1]), "");
  EXPECT_EQ(Text(heard[2]), "third");
  EXPECT_TRUE(two->Receive(0).empty());
  EXPECT_FALSE(two->closed());
}

TEST_F(ChannelTest, JoinsAMessageThatComesInPieces) {
  constexpr juce::uint32 kSize = 6;
  const std::string bytes = std::string(reinterpret_cast<const char*>(&kSize), 4) + "pieces";
  for (const char byte : bytes) {
    EXPECT_TRUE(two->Receive(0).empty());
    ASSERT_EQ(send(raw, &byte, 1, 0), 1);
  }
  const auto heard = two->Receive(1000);
  ASSERT_EQ(heard.size(), 1);
  EXPECT_EQ(Text(heard[0]), "pieces");
}

// So that a long song doesn't wait for one tick of the app after another. By default macOS has
// room for 8 KB.
TEST_F(ChannelTest, HasRoomForALongSong) {
  int room = 0;
  socklen_t size = sizeof room;
  ASSERT_EQ(getsockopt(raw, SOL_SOCKET, SO_SNDBUF, &room, &size), 0);
  EXPECT_GE(room, 400'000);
}

// A sampler's settings can be large, and the app may be busy.
TEST_F(ChannelTest, SendingNeverWaitsForTheOtherEnd) {
  const std::string large(20'000'000, 'x');
  one->Send(Block(large));
  one->Send(Block("after"));
  std::vector<juce::MemoryBlock> heard;
  while (heard.size() < 2) {
    one->Receive(0);  // Sends on.
    for (auto& message : two->Receive(0)) heard.push_back(std::move(message));
    ASSERT_FALSE(two->closed());
  }
  EXPECT_EQ(Text(heard[0]), large);
  EXPECT_EQ(Text(heard[1]), "after");
}

TEST_F(ChannelTest, SendsTheRestAsSoonAsThereIsRoom) {
  one->Send(Block(std::string(20'000'000, 'x')));
  std::atomic<bool> heard = false;
  std::thread reader([&] {
    while (!heard) heard = !two->Receive(100).empty();
    two->Send(Block("thanks"));
  });
  const auto start = std::chrono::steady_clock::now();
  while (one->Receive(10'000).empty()) ASSERT_FALSE(one->closed());
  EXPECT_LT(std::chrono::steady_clock::now() - start, std::chrono::seconds(9));
  reader.join();
}

TEST_F(ChannelTest, ManyThreadsCanSend) {
  constexpr int kEach = 500;
  const auto send = [&] {
    for (int i = 0; i < kEach; ++i) one->Send(Block("whole"));
  };
  std::thread a(send), b(send);
  int heard = 0;
  while (heard < 2 * kEach) {
    one->Receive(0);
    for (const auto& message : two->Receive(10)) {
      ASSERT_EQ(Text(message), "whole");
      ++heard;
    }
  }
  a.join();
  b.join();
}

TEST_F(ChannelTest, KnowsThatTheOtherEndHasGoneAfterItsLastWords) {
  one->Send(Block("last"));
  one.reset();
  EXPECT_EQ(two->Receive(1000).size(), 1);
  two->Receive(1000);
  EXPECT_TRUE(two->closed());
  two->Send(Block("too late"));  // And lives.
}

// A plug-in may have written over the engine's memory.
TEST_F(ChannelTest, GivesUpOnNonsense) {
  const std::string nonsense(64, '\xff');
  ASSERT_EQ(send(raw, nonsense.data(), nonsense.size(), 0), 64);
  EXPECT_TRUE(two->Receive(1000).empty());
  EXPECT_TRUE(two->closed());
}

}  // namespace
}  // namespace engine
