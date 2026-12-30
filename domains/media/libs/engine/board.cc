#include "domains/media/libs/engine/board.h"

#include <signal.h>

#include <initializer_list>

namespace engine {
namespace {

constinit thread_local int running = 0;  // The track, on this thread.
Board* crashes = nullptr;

void Record(int signal) {
  crashes->crashed = running != 0 ? running : Board::kNobody;
  raise(signal);  // Which ends it now, as this handles only the first.
}

}  // namespace

Running::Running(Board::Thread& thread, int track) : thread_(thread) {
  running = track;
  ++thread_.turns;
  thread_.track = track;
}

Running::~Running() {
  thread_.track = 0;
  running = 0;
}

void RecordCrashes(Board& board) {
  crashes = &board;
  struct sigaction action {};
  action.sa_handler = Record;
  action.sa_flags = static_cast<int>(SA_RESETHAND | SA_NODEFER);
  for (const int signal : {SIGABRT, SIGBUS, SIGFPE, SIGILL, SIGSEGV, SIGTRAP})
    sigaction(signal, &action, nullptr);
}

}  // namespace engine
