#include "domains/media/libs/engine/board.h"

#include <dlfcn.h>
#include <execinfo.h>
#include <signal.h>

#include <array>
#include <cstring>
#include <initializer_list>

namespace engine {

// One that there is or was. It is never deleted, as a crash on another thread may be reading it.
struct Suspect::Known {
  const int plugin;
  const std::string path;
  std::atomic<bool> has_window = false;
  std::atomic<bool> gone = false;
  Known* next = nullptr;
};

namespace {

// The latest. Read in the middle of a crash, so there is no lock to wait for.
constinit std::atomic<Suspect::Known*> suspects = nullptr;

constinit thread_local int running = 0;  // The plug-in, on this thread.
Board* crashes = nullptr;

bool IsIn(const char* file, const std::string& bundle) {
  return !bundle.empty() && std::strncmp(file, bundle.c_str(), bundle.size()) == 0 &&
         (file[bundle.size()] == '\0' || file[bundle.size()] == '/');
}

void Record(int signal) {
  crashes->crashed = running != 0 ? running : WhoseCode();
  raise(signal);  // Which ends it now, as this handles only the first.
}

}  // namespace

int WhoseCode() {
  std::array<void*, 64> calls;  // The latest first.
  const int count = backtrace(calls.data(), static_cast<int>(calls.size()));
  for (int i = 0; i < count; ++i) {
    Dl_info code;
    if (dladdr(calls[static_cast<size_t>(i)], &code) == 0 || code.dli_fname == nullptr) continue;
    int found = 0, last = 0, with_window = 0, last_with_window = 0;
    for (const auto* suspect = suspects.load(); suspect != nullptr; suspect = suspect->next) {
      if (suspect->gone || !IsIn(code.dli_fname, suspect->path)) continue;
      ++found, last = suspect->plugin;
      if (suspect->has_window) ++with_window, last_with_window = suspect->plugin;
    }
    if (found == 1) return last;
    if (found > 1) return with_window == 1 ? last_with_window : Board::kNobody;
  }
  return Board::kNobody;
}

Running::Running(Board::Thread& thread, int plugin) : thread_(thread), before_(running) {
  running = plugin;
  ++thread_.turns;
  thread_.plugin = plugin;
}

Running::~Running() {
  thread_.plugin = before_;
  running = before_;
}

Suspect::Suspect(int plugin, const std::string& path)
    : known_(*new Known{.plugin = plugin, .path = path}) {
  known_.next = suspects;
  while (!suspects.compare_exchange_weak(known_.next, &known_)) {
  }
}

Suspect::~Suspect() { known_.gone = true; }

void Suspect::SetWindow(bool open) { known_.has_window = open; }

void RecordCrashes(Board& board) {
  crashes = &board;
  void* here;
  backtrace(&here, 1);  // The first loads what it needs, which a crash can't.
  struct sigaction action {};
  action.sa_handler = Record;
  action.sa_flags = static_cast<int>(SA_RESETHAND | SA_NODEFER);
  for (const int signal : {SIGABRT, SIGBUS, SIGFPE, SIGILL, SIGSEGV, SIGTRAP})
    sigaction(signal, &action, nullptr);
}

}  // namespace engine
