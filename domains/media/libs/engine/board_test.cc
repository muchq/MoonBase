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
    while (board.message.plugin == 0 && board.audio.plugin == 0) std::this_thread::yield();
    const Running running(audio ? board.audio : board.message, 2);
    std::abort();
  };
  for (const bool audio : {false, true}) {
    board.crashed = board.audio.plugin = board.message.plugin = 0;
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

TEST_F(BoardTest, KnowsEveryWayToCrash) {
  for (const int signal : {SIGABRT, SIGBUS, SIGFPE, SIGILL, SIGSEGV, SIGTRAP}) {
    board.crashed = 0;
    EXPECT_EXIT(
        {
          RecordCrashes(board);
          const Running running(board.audio, 2);
          raise(signal);
        },
        ::testing::KilledBySignal(signal), "");
    EXPECT_EQ(board.crashed, 2) << signal;
  }
}

// A plug-in may run the message loop as it loads, and that asks another for its settings.
TEST_F(BoardTest, BlamesTheOuterCallOnceTheInnerHasReturned) {
  EXPECT_EXIT(
      {
        RecordCrashes(board);
        const Running outer(board.message, 1);
        { const Running inner(board.message, 2); }
        if (board.message.plugin == 1) std::abort();
      },
      ::testing::KilledBySignal(SIGABRT), "");
  EXPECT_EQ(board.crashed, 1);
}

}  // namespace
}  // namespace engine
