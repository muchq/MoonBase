#include "domains/media/libs/engine/channel.h"

#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>

namespace engine {
namespace {

using Size = juce::uint32;
constexpr Size kMostBytes = 1u << 30;

#ifdef MSG_NOSIGNAL
constexpr int kFlags = MSG_NOSIGNAL;
#else
constexpr int kFlags = 0;  // The socket says so itself.
#endif

bool Later() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR; }

}  // namespace

Channel::Channel(int socket) : socket_(socket) {
  // For all of its calls, as macOS sends and waits in spite of MSG_DONTWAIT.
  fcntl(socket_, F_SETFL, fcntl(socket_, F_GETFL) | O_NONBLOCK);
  const int room = 1 << 20;  // The system may allow less.
  setsockopt(socket_, SOL_SOCKET, SO_SNDBUF, &room, sizeof room);
  setsockopt(socket_, SOL_SOCKET, SO_RCVBUF, &room, sizeof room);
#ifdef SO_NOSIGPIPE
  const int on = 1;
  setsockopt(socket_, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
#endif
}

Channel::~Channel() { close(socket_); }

void Channel::Send(const juce::MemoryBlock& message) {
  const auto size = static_cast<Size>(message.getSize());
  const auto* const start = reinterpret_cast<const char*>(&size);
  const std::scoped_lock lock(lock_);
  out_.insert(out_.end(), start, start + sizeof size);
  out_.insert(out_.end(), message.begin(), message.end());
  Flush();
}

void Channel::Flush() {
  while (sent_ < out_.size()) {
    const auto sent = send(socket_, out_.data() + sent_, out_.size() - sent_, kFlags);
    if (sent < 0 && Later()) return;
    if (sent < 0) break;  // It has gone, and Receive says so.
    sent_ += static_cast<size_t>(sent);
  }
  out_.clear();
  sent_ = 0;
}

std::vector<juce::MemoryBlock> Channel::Receive(int wait_ms) {
  bool sending;
  {
    const std::scoped_lock lock(lock_);
    Flush();
    sending = !out_.empty();
  }
  pollfd ready{socket_, static_cast<short>(sending ? POLLIN | POLLOUT : POLLIN), 0};
  poll(&ready, 1, wait_ms);
  if (sending) {
    const std::scoped_lock lock(lock_);
    Flush();
  }

  // At most this much, so that one that never stops can't keep the caller here.
  for (int i = 0; i < 64 && !closed_; ++i) {
    char bytes[65536];
    const auto received = recv(socket_, bytes, sizeof bytes, 0);
    if (received < 0 && Later()) break;
    if (received <= 0) {
      closed_ = true;
    } else {
      in_.insert(in_.end(), bytes, bytes + received);
    }
  }

  std::vector<juce::MemoryBlock> messages;
  size_t read = 0;
  for (Size size; in_.size() - read >= sizeof size; read += sizeof size + size) {
    std::memcpy(&size, in_.data() + read, sizeof size);
    if (size > kMostBytes) {
      closed_ = true;
      break;
    }
    if (in_.size() - read - sizeof size < size) break;
    messages.emplace_back(in_.data() + read + sizeof size, size);
  }
  in_.erase(in_.begin(), in_.begin() + static_cast<std::ptrdiff_t>(read));
  return messages;
}

}  // namespace engine
