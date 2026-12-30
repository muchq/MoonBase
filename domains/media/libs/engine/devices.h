#ifndef DOMAINS_MEDIA_LIBS_ENGINE_DEVICES_H
#define DOMAINS_MEDIA_LIBS_ENGINE_DEVICES_H

#include <juce_core/juce_core.h>

#include <vector>

namespace engine {

// What the player chose to play through and from.
struct Choice {
  juce::String output;    // Or nothing for the system's.
  int buffer = 0;         // In samples, or 0 for the output's own.
  juce::StringArray off;  // The names of the keyboards that they turned off.
};

// Every keyboard of one name, as a player has nothing else to tell them by.
struct Input {
  juce::String name;
  bool on;        // Unless the player turned it off.
  int connected;  // How many there are.
  int open;       // Of those. Something else has the rest.
  bool operator==(const Input&) const = default;
};

// What there is to play through and from.
struct Devices {
  juce::StringArray outputs;
  juce::String playing;  // The output that does, or nothing if none does.
  double rate = 0.0;
  int buffer = 0;
  std::vector<int> buffers;  // That this output can have.
  std::vector<Input> inputs;
  bool operator==(const Devices&) const = default;
};

}  // namespace engine

#endif
