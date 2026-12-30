#ifndef DOMAINS_MEDIA_LIBS_ENGINE_ONE_AT_A_TIME_H
#define DOMAINS_MEDIA_LIBS_ENGINE_ONE_AT_A_TIME_H

#include <deque>
#include <functional>
#include <utility>

namespace engine {

// Runs tasks in turn on one thread, where a plug-in may run the message loop inside one of them:
// what arrives there waits until that one has ended.
class OneAtATime final {
 public:
  void Run(std::function<void()> task) {
    waiting_.push_back(std::move(task));
    if (busy_) return;
    busy_ = true;
    while (!waiting_.empty()) {
      const auto next = std::move(waiting_.front());
      waiting_.pop_front();
      next();
    }
    busy_ = false;
  }
  bool busy() const { return busy_; }

 private:
  std::deque<std::function<void()>> waiting_;
  bool busy_ = false;
};

}  // namespace engine

#endif
