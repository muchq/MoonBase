#ifndef DOMAINS_MEDIA_LIBS_ENGINE_CHAIN_H
#define DOMAINS_MEDIA_LIBS_ENGINE_CHAIN_H

#include <limits>
#include <map>
#include <vector>

#include "domains/media/libs/engine/curve.h"

namespace engine {

// One effect of a chain.
struct Link {
  int number = 0;
  bool on = true;  // Or the sound goes past it.
  // The chain that its sidechain has the sound of, or 0 for none, so that it hears itself. One that
  // isn't there is silent.
  int hears = 0;

  bool operator==(const Link&) const = default;
};

inline constexpr int kMix = std::numeric_limits<int>::min();

// Where the sound of a chain goes: into the mix or a bus.
struct Send {
  int to = kMix;
  float gain = 1.0f;
  // Of decibels, as a volume is, on top of that. Only for one of `sends`, not for `out`.
  Curve curve = {};

  bool operator==(const Send&) const = default;
};

// The effects that a track, a bus or the mix goes through in order, and where it goes after that.
struct Chain {
  std::vector<Link> links = {};
  bool silent = false;  // Nothing comes out of it.
  bool bus = false;     // Instead of an instrument it has what others send it.
  // After its volume, pan and mute, and so are the rest. Of the mix, neither counts.
  Send out = {};
  std::vector<Send> sends = {};  // Besides that, each to another bus.
  // It goes nowhere, but its outputs move others, as Curves have it. It is an instrument, and only
  // a sidechain can hear it.
  bool signals = false;
  // Those whose keys it has too as they are played by hand.
  std::vector<int> follows = {};

  bool operator==(const Chain&) const = default;
};

// By the number of the instrument, or kMix for all that goes there. Any other below 0 is of a bus,
// or of a track without an instrument. No sound can come back to where it has been.
using Chains = std::map<int, Chain>;

}  // namespace engine

#endif
