#ifndef DOMAINS_MEDIA_APPS_MULTIENVELOPE_SENDER_H
#define DOMAINS_MEDIA_APPS_MULTIENVELOPE_SENDER_H

#include <array>
#include <cstddef>
#include <span>

#include "domains/media/apps/multienvelope/bank.h"

namespace multienvelope {

// How an output is sent as a MIDI controller.
struct Route {
  int controller = 0;      // Or 0 for not at all.
  bool both_ways = false;  // It swings between -1 and 1, so 64 is its rest. Or between 0 and 1.

  bool operator==(const Route&) const = default;
};

// A level as a controller's value, 0..127.
int ValueOf(float level, bool both_ways);

// Turns the outputs into changes of MIDI controllers, a block at a time: one whenever a
// value is a new one, looked at every millisecond. It says everything once to begin with.
class Sender {
 public:
  // As many changes as a block sends. Each is 9 bytes in a juce::MidiBuffer, and a plug-in
  // format's has 2048. What doesn't fit is sent in the next block, if it still holds.
  static constexpr size_t kMost = 200;

  struct Change {
    int sample;  // Of the block.
    int controller;
    int value;

    bool operator==(const Change&) const = default;
  };

  void Prepare(float sample_rate);
  // Nothing has been said.
  void Reset();
  // Drops the changes of the block before.
  void StartBlock(const std::array<Route, kOutputs>& routes);
  // A sample of every output, in order.
  void Next(const Levels& levels);
  std::span<const Change> changes() const { return {changes_.data(), size_}; }

 private:
  int period_ = 48;
  int wait_ = 0;  // Samples until it looks again.
  int sample_ = 0;
  std::array<Route, kOutputs> routes_{};
  std::array<int, kOutputs> said_;  // The value each last sent, or -1.
  std::array<Change, kMost> changes_;
  size_t size_ = 0;
};

}  // namespace multienvelope

#endif
