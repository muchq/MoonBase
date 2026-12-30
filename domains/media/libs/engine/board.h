#ifndef DOMAINS_MEDIA_LIBS_ENGINE_BOARD_H
#define DOMAINS_MEDIA_LIBS_ENGINE_BOARD_H

#include <atomic>
#include <string>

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
  // Where the song is, in ticks, since it was last told to play or stop. `told` counts those.
  std::atomic<double> position;
  std::atomic<int> told;
};
static_assert(std::atomic<int>::is_always_lock_free && std::atomic<float>::is_always_lock_free &&
              std::atomic<double>::is_always_lock_free);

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

// Knows a plug-in by its code, for as long as this is here. A window, a timer or a thread of its
// own runs that outside any call that we make.
class Suspect {
 public:
  // `path` is the plug-in's file or bundle. An Audio Unit goes by another name, so nobody is
  // blamed for its code.
  Suspect(int plugin, const std::string& path);
  ~Suspect();
  Suspect(const Suspect&) = delete;
  Suspect& operator=(const Suspect&) = delete;

  // Of several with the same code, the one that has a window did it.
  void SetWindow(bool open);

  struct Known;

 private:
  static Known& Take(int plugin, const std::string& path);

  Known& known_;
};

// The plug-in whose code this thread was in last, or kNobody unless only one can be it. For the
// middle of a crash, so it takes no lock.
int WhoseCode();

// From now on, a crash of this process says on `board` whose it was.
void RecordCrashes(Board& board);

}  // namespace engine

#endif
