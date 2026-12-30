#include "domains/media/libs/engine/process.h"

#include <fcntl.h>
#include <spawn.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <csignal>
#include <string>
#include <utility>

#include "domains/media/libs/engine/messages.h"
#include "domains/media/libs/engine/modes.h"

extern char** environ;

namespace engine {
namespace {

// A file descriptor. No other program that the app starts gets it, and it is clear of those that
// the engine is given.
class File {
 public:
  explicit File(int descriptor) : descriptor_(fcntl(descriptor, F_DUPFD_CLOEXEC, 10)) {
    close(descriptor);
  }
  ~File() {
    if (descriptor_ >= 0) close(descriptor_);
  }
  File(const File&) = delete;
  File& operator=(const File&) = delete;

  int get() const { return descriptor_; }
  int Release() { return std::exchange(descriptor_, -1); }

 private:
  int descriptor_;
};

int OpenShared() {
  // macOS takes at most 31 characters.
  const auto name =
      "/engine" + juce::String::toHexString(juce::Random::getSystemRandom().nextInt64());
  const int shared = shm_open(name.toRawUTF8(), O_RDWR | O_CREAT | O_EXCL, 0600);
  shm_unlink(name.toRawUTF8());
  return shared;
}

}  // namespace

std::unique_ptr<Process> Process::Start(const juce::File& program) {
  const File shared(OpenShared());
  if (ftruncate(shared.get(), sizeof(Board)) != 0) return nullptr;
  void* const board =
      mmap(nullptr, sizeof(Board), PROT_READ | PROT_WRITE, MAP_SHARED, shared.get(), 0);
  if (board == MAP_FAILED) return nullptr;
  int ends[2] = {-1, -1};
  socketpair(AF_UNIX, SOCK_STREAM, 0, ends);
  File ours(ends[0]);
  const File theirs(ends[1]);
  auto process = std::unique_ptr<Process>(new Process(static_cast<Board*>(board), ours.Release()));

  posix_spawn_file_actions_t files;
  posix_spawn_file_actions_init(&files);
  posix_spawn_file_actions_adddup2(&files, theirs.get(), kChannelFile);
  posix_spawn_file_actions_adddup2(&files, shared.get(), kBoardFile);
  auto path = program.getFullPathName().toStdString();
  std::string mode = kEngineMode;
  char* const arguments[] = {path.data(), mode.data(), nullptr};
  const int failed = posix_spawn(&process->id_, path.c_str(), &files, nullptr, arguments, environ);
  posix_spawn_file_actions_destroy(&files);
  if (failed != 0) process->id_ = 0;
  return failed == 0 ? std::move(process) : nullptr;
}

Process::~Process() {
  if (id_ != 0) {
    kill(id_, SIGKILL);
    while (waitpid(id_, nullptr, 0) < 0 && errno == EINTR) {
    }
  }
  munmap(board_, sizeof(Board));
}

void Process::Interrupt() {
  if (id_ != 0) kill(id_, SIGABRT);
}

std::optional<int> Process::Status() {
  int status;
  if (id_ != 0 && waitpid(id_, &status, WNOHANG) == id_) {
    status_ = status;
    id_ = 0;
  }
  return status_;
}

}  // namespace engine
