#include <array>
#include <chrono>
#include <thread>

#include "domains/media/libs/engine/server.h"

int main() {
  return engine::Serve([](engine::Rack& rack) {
    constexpr int kRate = 48000, kBlock = 480;
    rack.Prepare(kRate, kBlock);
    std::thread([&rack] {
      std::array<std::array<float, kBlock>, 2> audio;
      const std::array out{audio[0].data(), audio[1].data()};
      for (auto next = std::chrono::steady_clock::now();;) {
        rack.Play(out.data(), 2, kBlock, 0.0);
        std::this_thread::sleep_until(next += std::chrono::milliseconds(1000 * kBlock / kRate));
      }
    }).detach();
  });
}
