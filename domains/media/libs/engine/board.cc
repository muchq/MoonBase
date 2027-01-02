#include "domains/media/libs/engine/board.h"

#include <dlfcn.h>
#include <execinfo.h>
#include <signal.h>
#include <sys/mman.h>

#include <array>
#include <cstring>
#include <initializer_list>

#include "domains/media/libs/engine/nonblocking.h"

namespace engine {

// One that there is, or whose place the next with its path takes. It is never deleted, as a crash
// on another thread may be reading it.
struct Suspect::Known {
  const std::string path;
  std::atomic<int> plugin = 0;  // Or 0 for none.
  std::atomic<bool> has_window = false;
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

// Where this thread records its crash, as it may have used up its own stack.
class CrashStack {
 public:
  CrashStack() {
    stack_t now;
    if (sigaltstack(nullptr, &now) != 0 || (now.ss_flags & SS_DISABLE) == 0) return;
    void* const memory =
        mmap(nullptr, kSize, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (memory == MAP_FAILED) return;
    stack_t mine{};
    mine.ss_sp = memory;
    mine.ss_size = kSize;
    if (sigaltstack(&mine, nullptr) == 0)
      memory_ = memory;
    else
      munmap(memory, kSize);
  }
  ~CrashStack() {
    if (memory_ == nullptr) return;
    stack_t none{};
    none.ss_flags = SS_DISABLE;
    none.ss_size = kSize;  // macOS checks it even so.
    if (sigaltstack(&none, nullptr) == 0) munmap(memory_, kSize);
  }
  CrashStack(const CrashStack&) = delete;
  CrashStack& operator=(const CrashStack&) = delete;

 private:
  static constexpr size_t kSize = 128 * 1024;
  void* memory_ = nullptr;
};

}  // namespace

int WhoseCode() {
  std::array<void*, 64> calls;  // The latest first.
  const int count = backtrace(calls.data(), static_cast<int>(calls.size()));
  for (int i = 0; i < count; ++i) {
    Dl_info code;
    if (dladdr(calls[static_cast<size_t>(i)], &code) == 0 || code.dli_fname == nullptr) continue;
    int found = 0, last = 0, with_window = 0, last_with_window = 0;
    for (const auto* suspect = suspects.load(); suspect != nullptr; suspect = suspect->next) {
      const int plugin = suspect->plugin;
      if (plugin == 0 || !IsIn(code.dli_fname, suspect->path)) continue;
      ++found, last = plugin;
      if (suspect->has_window) ++with_window, last_with_window = plugin;
    }
    if (found == 1) return last;
    if (found > 1) return with_window == 1 ? last_with_window : Board::kNobody;
  }
  return Board::kNobody;
}

static void HaveCrashStack() {
  // Only as a thread first calls a plug-in, when it has played nothing yet.
  const MayBlock may_block;
  thread_local const CrashStack crash_stack;
}

Running::Running(Board::Thread& thread, int plugin) : thread_(thread), before_(running) {
  HaveCrashStack();
  running = plugin;
  ++thread_.turns;
  thread_.plugin = plugin;
}

Running::~Running() {
  thread_.plugin = before_;
  running = before_;
}

Suspect::Known& Suspect::Take(int plugin, const std::string& path) {
  for (auto* known = suspects.load(); known != nullptr; known = known->next)
    if (int none = 0; known->path == path && known->plugin.compare_exchange_strong(none, plugin))
      return *known;
  auto* const known = new Known{.path = path, .plugin = plugin, .next = suspects};
  while (!suspects.compare_exchange_weak(known->next, known)) {
  }
  return *known;
}

Suspect::Suspect(int plugin, const std::string& path) : known_(Take(plugin, path)) {}

Suspect::~Suspect() {
  known_.has_window = false;
  known_.plugin = 0;
}

void Suspect::SetWindow(bool open) { known_.has_window = open; }

void RecordCrashes(Board& board) {
  crashes = &board;
  void* here;
  backtrace(&here, 1);  // The first loads what it needs, which a crash can't.
  struct sigaction action {};
  action.sa_handler = Record;
  action.sa_flags = static_cast<int>(SA_RESETHAND | SA_NODEFER | SA_ONSTACK);
  for (const int signal : {SIGABRT, SIGBUS, SIGFPE, SIGILL, SIGSEGV, SIGTRAP})
    sigaction(signal, &action, nullptr);
}

}  // namespace engine
