#ifndef DOMAINS_MEDIA_LIBS_ENGINE_CHAIN_H
#define DOMAINS_MEDIA_LIBS_ENGINE_CHAIN_H

#include <limits>
#include <map>
#include <vector>

namespace engine {

// One effect of a chain.
struct Link {
  int number = 0;
  bool on = true;  // Or the sound goes past it.

  bool operator==(const Link&) const = default;
};

// The effects that a track, or the mix, goes through in order.
struct Chain {
  std::vector<Link> links = {};
  bool silent = false;  // Nothing comes out of it.

  bool operator==(const Chain&) const = default;
};

// By the number of the instrument, or kMix for all of them together. Any other below 0 is of a
// track without one.
using Chains = std::map<int, Chain>;
inline constexpr int kMix = std::numeric_limits<int>::min();

}  // namespace engine

#endif
