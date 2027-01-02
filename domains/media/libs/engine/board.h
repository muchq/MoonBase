#ifndef DOMAINS_MEDIA_LIBS_ENGINE_BOARD_H
#define DOMAINS_MEDIA_LIBS_ENGINE_BOARD_H

#include <array>
#include <atomic>
#include <cstdint>
#include <string>

namespace engine {

// What someone played by hand, and where in the song they heard it.
struct Played {
  double tick;
  int pass;  // How many times the loop had gone round since the song last started.
  int plugin;
  int told;  // What the board said while that played.
  std::array<std::uint8_t, 3> data;
};

// Those that the app has yet to take. One thread adds them and one takes them.
class Captures {
 public:
  static constexpr unsigned kMost = 1024;

  // Lost if there is no room.
  void Add(const Played& played) {
    const unsigned end = end_.load(std::memory_order_relaxed);
    if (end - begin_.load(std::memory_order_acquire) == kMost) return;
    all_[end % kMost] = played;
    end_.store(end + 1, std::memory_order_release);
  }
  // See Board.
  void Touch() {
    for (auto& each : all_) {
      volatile std::uint8_t* const byte = each.data.data();
      *byte = *byte;
    }
  }
  template <typename Each>
  void Take(const Each& each) {
    const unsigned end = end_.load(std::memory_order_acquire);
    unsigned begin = begin_.load(std::memory_order_relaxed);
    if (end - begin > kMost) begin = end;  // A plug-in wrote over it.
    for (; begin != end; ++begin) each(all_[begin % kMost]);
    begin_.store(end, std::memory_order_release);
  }

 private:
  std::atomic<unsigned> begin_, end_;
  std::array<Played, kMost> all_;
};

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
  // The same of what each plug-in adds to the mix.
  static constexpr int kPeaks = 1024;
  std::array<std::atomic<float>, kPeaks> peaks;
  // Two that are that far apart share one.
  std::atomic<float>& PeakOf(int plugin) { return peaks[static_cast<unsigned>(plugin) % kPeaks]; }
  // Where the song is, in ticks, since it was last told to play or stop. `told` counts those.
  std::atomic<double> position;
  std::atomic<int> told;
  std::atomic<int> pass;   // How many times the loop has gone round since the song started.
  std::atomic<int> count;  // The beats left of the count before it starts.
  // The most of its time that the sound has taken since the app last looked, where 1 is all of it.
  std::atomic<float> load;
  std::atomic<bool> lacked;    // Part of a sound file that wasn't read in time, since then.
  std::atomic<bool> received;  // Something from a MIDI keyboard, since the app last looked.
  Captures played;

  // So that the audio thread is the first to touch none of it. Changes nothing.
  void Touch() {
    for (auto& each : peaks) {
      float last = each;
      each.compare_exchange_strong(last, last);
    }
    played.Touch();
  }
};
static_assert(std::atomic<bool>::is_always_lock_free && std::atomic<int>::is_always_lock_free &&
              std::atomic<float>::is_always_lock_free && std::atomic<double>::is_always_lock_free);

// Of one that says the most of something. The app may take the last one at any moment.
inline void Raise(std::atomic<float>& peak, float to) {
  float last = peak;
  while (to > last && !peak.compare_exchange_weak(last, to)) {
  }
}

// For each thread that calls plug-ins, so that a crash is known even if it has used up its stack.
// Only the first time on each thread does anything, and that may block, so call it before the
// thread plays anything.
void GetReadyForCrashes();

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
