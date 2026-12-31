#include "domains/media/libs/engine/board.h"

#include <dlfcn.h>
#include <gtest/gtest.h>
#include <sys/mman.h>
#include <sys/wait.h>

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <string>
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

int Overflow(volatile int* above) {
  if (above[0] < 0) return 0;
  volatile int here[1024];
  here[0] = above[0] + 1;
  return Overflow(here) + here[0];
}

TEST_F(BoardTest, BlamesTheOneThatUsedUpItsStack) {
  EXPECT_EXIT(
      {
        RecordCrashes(board);
        std::thread([&] {
          const Running running(board.audio, 2);
          int top = 0;
          std::_Exit(Overflow(&top));
        }).join();
      },
      [](int status) { return WIFSIGNALED(status); }, "");
  EXPECT_EQ(board.crashed, 2);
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

TEST_F(BoardTest, WhatWasPlayedArrivesInOrderAndWhole) {
  constexpr int kAll = 200000;
  std::atomic<bool> done = false;
  std::thread audio([&] {
    for (int i = 1; i <= kAll; ++i) board.played.Add({static_cast<double>(i), i, i, i, {}});
    done = true;
  });
  int last = 0;
  const auto take = [&] {
    board.played.Take([&](const Played& played) {
      EXPECT_GT(played.pass, last);
      EXPECT_EQ(played.tick, played.pass);
      EXPECT_EQ(played.told, played.pass);
      last = played.pass;
    });
  };
  while (!done) take();
  audio.join();
  take();
  EXPECT_GE(last, static_cast<int>(Captures::kMost));
}

// A plug-in can write anywhere before it crashes.
TEST_F(BoardTest, TakesNothingOnceItIsWrittenOver) {
  std::memset(static_cast<void*>(&board.played), 0x55, sizeof(unsigned));
  int taken = 0;
  board.played.Take([&](const Played&) { ++taken; });
  EXPECT_EQ(taken, 0);
  board.played.Add({});
  board.played.Take([&](const Played&) { ++taken; });
  EXPECT_EQ(taken, 1);
}

}  // namespace
}  // namespace engine
