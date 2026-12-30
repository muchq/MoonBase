#ifndef DOMAINS_MEDIA_LIBS_ENGINE_CHANNEL_H
#define DOMAINS_MEDIA_LIBS_ENGINE_CHANNEL_H

#include <juce_core/juce_core.h>

#include <mutex>
#include <vector>

namespace engine {

// One end of a socket that carries whole messages between two processes. Neither end ever waits
// for the other to read: what doesn't fit yet goes with a later Send or Receive.
class Channel {
 public:
  // Closes `socket` in the end.
  explicit Channel(int socket);
  ~Channel();
  Channel(const Channel&) = delete;
  Channel& operator=(const Channel&) = delete;

  // On any thread.
  void Send(const juce::MemoryBlock& message);
  // What has arrived, after waiting for up to `wait_ms` if nothing has. On one thread.
  std::vector<juce::MemoryBlock> Receive(int wait_ms);
  // The other end has gone, or sends nonsense. Known only from a Receive.
  bool closed() const { return closed_; }

 private:
  void Flush();

  const int socket_;
  bool closed_ = false;
  std::vector<char> in_;
  std::mutex lock_;
  std::vector<char> out_;
  size_t sent_ = 0;  // Of `out_`.
};

}  // namespace engine

#endif
