// What --config=rtsan can't see of a thread that may not wait: see nonblocking.h.

#include <gtest/gtest.h>
#include <malloc.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/resource.h>

#include <array>
#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "domains/media/libs/engine/chain.h"
#include "domains/media/libs/engine/rack.h"
#include "domains/media/libs/engine/testing/rack_test.h"

namespace engine {
namespace {

using testing::Effect;
using testing::kBlock;
using testing::Tone;

constexpr int kTrack = -20, kBus = -21;
constexpr Tick kBeat = kTicksPerBeat;

std::atomic<bool> stopped = false, goes_on = false;
static_assert(std::atomic<bool>::is_always_lock_free);

void Stop(int) {
  stopped = true;
  while (!goes_on) sched_yield();
  stopped = false;
}

class AudioThreadTest : public testing::RackTest {
 protected:
  // Whether a block had to wait while the thread that goes round with `change` was stopped
  // somewhere in it.
  bool WaitsFor(const std::function<void(int)>& change) {
    std::atomic<bool> done = false;
    std::atomic<int> asked = 1, played = 0;
    std::thread audio([&] {
      std::array<std::array<float, kBlock>, 2> sides;
      const std::array out{sides[0].data(), sides[1].data()};
      while (!done)
        if (asked != played) {
          rack.Play(out.data(), 2, kBlock, 0.0);
          ++played;
        }
    });
    while (played != asked) std::this_thread::yield();  // As its first block may wait.
    signal(SIGUSR1, Stop);
    std::thread changes([&] {
      for (int i = 0; !done; ++i) change(i);
    });
    using std::chrono::steady_clock;
    bool waits = false;
    for (int i = 0; i < 300 && !waits; ++i) {
      while (stopped) std::this_thread::yield();
      goes_on = false;
      pthread_kill(changes.native_handle(), SIGUSR1);
      while (!stopped) std::this_thread::yield();
      const int wanted = ++asked;
      const auto end = steady_clock::now() + std::chrono::seconds(10);
      while (played != wanted && steady_clock::now() < end) std::this_thread::yield();
      waits = played != wanted;
      goes_on = true;
      while (played != wanted) std::this_thread::yield();
    }
    done = true;
    changes.join();
    audio.join();
    return waits;
  }
};

// As the system may stop any thread for longer than a block lasts.
TEST_F(AudioThreadTest, WaitsForNoThreadThatIsStoppedInTheMiddleOfAChange) {
  Tone tone(0.25f);
  rack.Add(1, tone);
  rack.PlaySong(0);
  EXPECT_FALSE(WaitsFor([&](int i) {
    rack.SetMix(1, {.pan = i % 2 * 0.5});
    rack.SetNotes(1, {{0, kBeat}, {kBeat, i % 2 * kBeat}});
    rack.SetCurves(1, {.volume = {{0, 0.0f}, {kBeat, -6.0f}}});
    rack.SetTimeline({.tempo = {{0, 120.0 + i % 2}}});
  }));
}

TEST_F(AudioThreadTest, WaitsForNoThreadThatIsStoppedAsItSendsAKey) {
  Tone tone(0.25f);
  rack.Add(1, tone);
  EXPECT_FALSE(WaitsFor([&](int) { Press(1); }));
}

// Or the song would wait for the first plug-in that is added to it.
TEST_F(AudioThreadTest, IsReadyForACrashBeforeItHasAPlugin) {
  bool ready = false;
  std::thread([&] {
    Hear();
    stack_t stack;
    ready = sigaltstack(nullptr, &stack) == 0 && (stack.ss_flags & SS_DISABLE) == 0;
  }).join();
  EXPECT_TRUE(ready);
}

// Has more for signals to move than fit in a page.
class Knobs final : public testing::Instrument {
 public:
  Knobs() : Instrument(2, 2) {
    for (int i = 0; i < 300; ++i) {
      const auto id = std::to_string(i);
      addParameter(new juce::AudioParameterFloat(juce::ParameterID(id, 1), id,
                                                 juce::NormalisableRange<float>(0.0f, 1.0f), 0.0f));
      curves.parameters[id] = {{0, 0.0f}};
      curves.signals.push_back({2, 0, Signal::To::kParameter, id, 0.5f});
    }
  }
  void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}

  Curves curves;
};

// As the app shares it with the engine.
struct FreshBoard {
  ~FreshBoard() { munmap(board, sizeof(Board)); }
  Board* const board = static_cast<Board*>(
      mmap(nullptr, sizeof(Board), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0));
};

long Touched() {
  rusage usage;
  getrusage(RUSAGE_THREAD, &usage);
  return usage.ru_minflt + usage.ru_majflt;
}

// Plays a song with some of everything. Returns how many pages were new as it played.
long PlaySong() {
  constexpr int kLong = 4096;  // Of each block.
  const FreshBoard fresh;
  Rack rack(*fresh.board);
  rack.Prepare(48000, 512);
  Tone one(0.25f), two(0.5f);
  Effect late(1.0f, 0.0f, 3000), later(1.0f, 0.0f, 2000), hears(1.0f);
  Knobs knobs;
  juce::AudioBuffer<float> sound(2, 4 * 24000);
  sound.clear();
  rack.SetChains({{1, {.links = {{10}}, .out = {kBus}, .sends = {{kTrack, 0.5f}}}},
                  {2, {.signals = true}},
                  {kTrack, {.bus = true}},
                  {kBus, {.links = {{11}, {13}}, .bus = true}},
                  {kMix, {.links = {{12, true, 1}}}}});
  rack.SetSounds(kTrack,
                 {{std::make_shared<const Recording>(48000, std::move(sound)), 0, 4 * kBeat}});
  rack.SetCurves(1, {.volume = {{0, 0.0f}, {8 * kBeat, -12.0f}},
                     .signals = {{2, 0, Signal::To::kPan, {}, 0.5f}}});
  std::vector<Note> notes;  // More at once than are in a page.
  for (Tick at = 2 * kBeat; at < 8 * kBeat; at += 3)
    for (std::uint8_t key = 60; key < 68; ++key) notes.push_back({at, 2, key});
  rack.SetNotes(1, notes);
  rack.SetNotes(2, notes);
  rack.Add(1, one);
  rack.Add(2, two);
  rack.Add(10, late);
  rack.Add(11, later);
  rack.Add(12, hears);
  rack.SetCurves(13, knobs.curves);
  rack.Add(13, knobs);
  rack.SetTimeline({.loop = Loop{0, 8 * kBeat}, .metronome = true});
  rack.Prepare(48000, kLong);  // As the output changes before any of it has played.
  std::array<std::vector<float>, 2> sides;
  for (auto& side : sides) side.resize(kLong);  // All zeros, so it is touched.
  const std::array out{sides[0].data(), sides[1].data()};
  rack.PlaySong(0);
  const long before = Touched();
  for (int i = 0; i < 100; ++i) {
    for (int key = 0; key < 20; ++key)
      rack.Send(1, juce::MidiMessage::noteOn(1, key, 0.5f).withTimeStamp(i * kLong / 48000.0));
    rack.Play(out.data(), 2, kLong, i * kLong / 48000.0);
  }
  return Touched() - before;
}

// The system finds memory for a page as it is first touched, which may take longer than a block
// lasts.
TEST_F(AudioThreadTest, IsTheFirstToTouchNoMemory) {
#if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer)
  GTEST_SKIP() << "They touch some of their own";
#endif
  mallopt(M_MMAP_THRESHOLD, 4096);  // So that what is larger than a page is always new.
  PlaySong();                       // As the code itself is in pages too.
  EXPECT_EQ(PlaySong(), 0);
}

}  // namespace
}  // namespace engine
