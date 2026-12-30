#ifndef DOMAINS_MEDIA_LIBS_ENGINE_BOARD_H
#define DOMAINS_MEDIA_LIBS_ENGINE_BOARD_H

#include <atomic>

namespace engine {

// Memory that the app and the engine share, so that what the engine was doing outlives it.
// All zeros to begin with.
struct Board {
  // A thread that runs plug-ins, by the numbers that Rack has for them. `turns` counts what it has
  // begun, so a plug-in has hung if both stay the same for too long.
  struct Thread {
    std::atomic<int> plugin;
    std::atomic<unsigned> turns;
  };
  Thread audio, message;
  static constexpr int kNobody = -1;
  std::atomic<int> crashed;  // The plug-in, or kNobody if it was none that we ran.
  std::atomic<float> peak;   // The loudest since the app last took it.
};
static_assert(std::atomic<int>::is_always_lock_free && std::atomic<float>::is_always_lock_free);

// Around every call to a plug-in.
class Running {
 public:
  Running(Board::Thread& thread, int plugin);
  ~Running();
  Running(const Running&) = delete;
  Running& operator=(const Running&) = delete;

 private:
  Board::Thread& thread_;
  const int before_;
};

// From now on, a crash of this process says on `board` whose it was.
void RecordCrashes(Board& board);

}  // namespace engine

#endif
