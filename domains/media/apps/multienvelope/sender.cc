#include "domains/media/apps/multienvelope/sender.h"

#include <algorithm>
#include <cmath>

namespace multienvelope {

int ValueOf(float level, bool both_ways) {
  const float value = both_ways ? 63.5f + 63.5f * level : 127.0f * level;
  return std::clamp(static_cast<int>(std::lround(value)), 0, 127);
}

void Sender::Prepare(float sample_rate) {
  period_ = std::max(1, static_cast<int>(std::lround(sample_rate / 1000.0f)));
  Reset();
}

void Sender::Reset() {
  said_.fill(-1);
  wait_ = 0;
  size_ = 0;
}

void Sender::StartBlock(const std::array<Route, kOutputs>& routes) {
  for (size_t i = 0; i < kOutputs; ++i)
    if (routes[i].controller != routes_[i].controller) said_[i] = -1;
  routes_ = routes;
  sample_ = 0;
  size_ = 0;
}

void Sender::Next(const Levels& levels) {
  const int sample = sample_++;
  if (wait_-- > 0) return;
  wait_ = period_ - 1;
  for (size_t i = 0; i < kOutputs; ++i) {
    if (routes_[i].controller == 0) continue;
    const int value = ValueOf(levels[i], routes_[i].both_ways);
    if (value == said_[i] || size_ == kMost) continue;
    changes_[size_++] = {sample, routes_[i].controller, value};
    said_[i] = value;
  }
}

}  // namespace multienvelope
