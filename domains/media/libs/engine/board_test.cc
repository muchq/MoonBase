#include "domains/media/libs/engine/board.h"

#include <dlfcn.h>
#include <gtest/gtest.h>
#include <sys/mman.h>

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <string>
#include <thread>

#include "domains/media/libs/audio/testing/allocations.h"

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

// This program is the plug-in.
std::string Here() {
  Dl_info here;
  EXPECT_NE(dladdr(reinterpret_cast<void*>(&Here), &here), 0);
  return here.dli_fname;
}

TEST_F(BoardTest, BlamesTheOneWhoseCodeItWasOutsideAnyCall) {
  for (const auto& [path, blamed] :
       {std::pair{Here(), 2}, std::pair{Here().substr(0, Here().size() - 1), Board::kNobody},
        std::pair{std::string(), Board::kNobody}}) {
    board.crashed = 0;
    EXPECT_EXIT(
        {
          RecordCrashes(board);
          const Suspect one(2, path);
          const Suspect other(3, "/elsewhere");
          std::abort();
        },
        ::testing::KilledBySignal(SIGABRT), "");
    EXPECT_EQ(board.crashed, blamed) << path;
  }
}

TEST_F(BoardTest, OfThoseWithTheSameCodeBlamesTheOneWithAWindow) {
  for (const bool both : {false, true}) {
    board.crashed = 0;
    EXPECT_EXIT(
        {
          RecordCrashes(board);
          Suspect one(1, Here());
          Suspect two(2, Here());
          two.SetWindow(true);
          one.SetWindow(both);
          std::abort();
        },
        ::testing::KilledBySignal(SIGABRT), "");
    EXPECT_EQ(board.crashed, both ? Board::kNobody : 2);
  }
}

TEST_F(BoardTest, BlamesNoneThatHasGone) {
  EXPECT_EXIT(
      {
        RecordCrashes(board);
        { const Suspect gone(2, Here()); }
        std::abort();
      },
      ::testing::KilledBySignal(SIGABRT), "");
  EXPECT_EQ(board.crashed, Board::kNobody);
}

// One thread crashes as another unloads a plug-in. Only tsan is sure to notice.
TEST_F(BoardTest, LooksForWhoseCodeItIsAsPluginsGo) {
  std::atomic<bool> done = false;
  std::thread unloading([&] {
    for (int i = 0; i < 2000; ++i) {
      const Suspect gone(2, Here());
      std::this_thread::sleep_for(std::chrono::microseconds(10));
    }
    done = true;
  });
  while (!done) {
    const int blamed = WhoseCode();
    EXPECT_TRUE(blamed == 2 || blamed == Board::kNobody) << blamed;
  }
  unloading.join();
}

TEST_F(BoardTest, LoadingOneAgainTakesNoMoreMemory) {
  const std::string path = "/a path that is too long to be kept in the string itself";
  { const Suspect first(1, path); }
  EXPECT_EQ(audio::testing::AllocationsIn([&] {
              for (int i = 2; i < 100; ++i) const Suspect again(i, path);
            }),
            0);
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
