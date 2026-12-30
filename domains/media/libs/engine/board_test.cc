#include "domains/media/libs/engine/board.h"

#include <gtest/gtest.h>
#include <sys/mman.h>

#include <csignal>
#include <cstdlib>
#include <thread>

namespace engine {
namespace {

class BoardTest : public ::testing::Test {
 protected:
  // Where what the process that crashes writes can be read.
  Board& board = *static_cast<Board*>(
      mmap(nullptr, sizeof(Board), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0));
};

// One loads while the others play.
TEST_F(BoardTest, BlamesTheThreadThatCrashedWhenBothAreBusy) {
  const auto crash = [&](bool audio) {
    RecordCrashes(board);
    std::thread other([&] {
      const Running running(audio ? board.message : board.audio, 1);
      for (;;) std::this_thread::sleep_for(std::chrono::seconds(1));
    });
    while (board.message.track == 0 && board.audio.track == 0) std::this_thread::yield();
    const Running running(audio ? board.audio : board.message, 2);
    std::abort();
  };
  for (const bool audio : {false, true}) {
    board.crashed = board.audio.track = board.message.track = 0;
    EXPECT_EXIT(crash(audio), ::testing::KilledBySignal(SIGABRT), "");
    EXPECT_EQ(board.crashed, 2);
  }
}

TEST_F(BoardTest, BlamesNobodyOnceTheCallHasReturned) {
  EXPECT_EXIT(
      {
        RecordCrashes(board);
        { const Running running(board.audio, 2); }
        std::abort();
      },
      ::testing::KilledBySignal(SIGABRT), "");
  EXPECT_EQ(board.crashed, Board::kNobody);
}

}  // namespace
}  // namespace engine
