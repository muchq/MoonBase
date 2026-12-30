#ifndef DOMAINS_MEDIA_LIBS_ENGINE_RACK_H
#define DOMAINS_MEDIA_LIBS_ENGINE_RACK_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>

#include "domains/media/libs/engine/board.h"

namespace engine {

// Plays plug-ins side by side and mixes them. The audio thread never waits for the others.
class Rack {
 public:
  explicit Rack(Board& board);
  ~Rack();

  // For the message thread. Each plug-in has a number of its own, from 1.

  // How it will be played: `block` is the most samples at once. Not while it plays. What waits is
  // lost, so each plug-in starts with nothing held.
  void Prepare(double rate, int block);
  double rate() const { return rate_; }
  int block() const { return block_; }
  // `plugin` is ready to play, and outlives its place here.
  void Add(int number, juce::AudioProcessor& plugin);
  // Once this returns, nothing plays it.
  void Remove(int number);

  // On any thread. A message of up to three bytes, for the next block. It lands as far into that as
  // its time was into the last one, so every note is equally late and rhythm survives long blocks.
  void Send(int number, const juce::MidiMessage& message);

  // For the audio thread. Fills all of `out`. `now` is on the clock of the messages' times.
  void Play(float* const* out, int channels, int samples, double now);

 private:
  struct Unit;
  using Units = std::vector<Unit*>;
  // Returns once the audio thread has let go of the last ones.
  void Swap(std::unique_ptr<const Units> units);
  void PlayBlock(const Units& units, float* const* out, int channels, int start, int samples);

  Board& board_;
  double rate_ = 48000;
  int block_ = 512;
  std::map<int, std::unique_ptr<Unit>> all_;
  std::unique_ptr<const Units> owned_;  // What `units_` points to.
  std::atomic<const Units*> units_ = nullptr;
  std::atomic<const Units*> in_use_ = nullptr;  // By the audio thread.

  std::optional<double> last_;  // When the last block played, if one has since Prepare.

  struct Event {
    int number, size;
    double time;
    std::array<juce::uint8, 3> data;
  };
  static constexpr int kMostEvents = 1024;
  std::mutex sending_;  // Only among those that do.
  juce::AbstractFifo waiting_{kMostEvents};
  std::array<Event, kMostEvents> events_{};
};

}  // namespace engine

#endif
