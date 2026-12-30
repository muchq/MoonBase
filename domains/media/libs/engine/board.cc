#include "domains/media/libs/engine/board.h"

#include <signal.h>

#include <initializer_list>

namespace engine {
namespace {

constinit thread_local int running = 0;  // The plug-in, on this thread.
Board* crashes = nullptr;

void Record(int signal) {
  crashes->crashed = running != 0 ? running : Board::kNobody;
  raise(signal);  // Which ends it now, as this handles only the first.
}

}  // namespace

Running::Running(Board::Thread& thread, int plugin) : thread_(thread), before_(running) {
  running = plugin;
  ++thread_.turns;
  thread_.plugin = plugin;
}

Running::~Running() {
  thread_.plugin = before_;
  running = before_;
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
