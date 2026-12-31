#include "domains/media/libs/engine/watchdog.h"

#include <sys/wait.h>

#include <algorithm>
#include <csignal>

#include "domains/media/libs/engine/process.h"

namespace engine {
namespace {

constexpr int kWordsTake = 50;  // To say where it was stuck.

}  // namespace

int Watchdog::Watch::Still(unsigned now) {
  still = now == turns ? still + 1 : 0;
  turns = now;
  return still;
}

std::optional<Watchdog::Death> Watchdog::Look() {
  const auto status = process_.Status();  // First, as it records a crash before it goes.
  const auto& board = process_.board();
  if (const int crashed = board.crashed; crashed != 0)
    return Death{std::max(crashed, 0), interrupted_};
  if (status) {
    // One that left without a crash of its own to record: a plug-in ended it, or used up its stack.
    // macOS says SIGILL for the last. Anything else that ends it comes from outside.
    const bool from_within = WIFEXITED(*status) || WTERMSIG(*status) == SIGSEGV ||
                             WTERMSIG(*status) == SIGBUS || WTERMSIG(*status) == SIGILL;
    // The message thread is seldom in a plug-in, so one that it was in is the likelier.
    const int running = board.message.plugin != 0 ? board.message.plugin : board.audio.plugin;
    return Death{from_within ? running : 0, false};
  }
  const int playing = board.audio.plugin;
  if (audio_.Still(board.audio.turns) > longest_block_ && playing != 0) return Death{playing, true};
  if (message_.Still(board.message.turns) > patience_) {
    const int asked = board.message.plugin;
    if (asked != 0 || interrupted_) return Death{asked, true};
    process_.Interrupt();
    interrupted_ = true;
    message_.still -= kWordsTake;
  }
  return std::nullopt;
}

}  // namespace engine
