#ifndef DOMAINS_MEDIA_APPS_MAGPIE_HANDOFF_H
#define DOMAINS_MEDIA_APPS_MAGPIE_HANDOFF_H

#include <atomic>
#include <memory>
#include <utility>

namespace magpie {

// Gets something large to the audio thread, which never waits, allocates or frees for it. It
// keeps hold of the one before too, until the next is given.
template <typename T>
class Handoff {
 public:
  using Held = std::shared_ptr<const T>;

  Handoff() = default;
  Handoff(const Handoff&) = delete;
  Handoff& operator=(const Handoff&) = delete;
  // Once the audio has stopped.
  ~Handoff() {
    delete next_.load();
    Free(done_.load());
    delete now_;
  }

  // From any thread but that one, and one at a time.
  void Give(Held thing) {
    delete next_.exchange(new Node{std::move(thing)});
    Free(done_.exchange(nullptr));
  }

  // The last one given, on the audio thread. Good until it next asks. Null if there is none.
  const T* Take() {
    if (Node* const next = next_.exchange(nullptr)) {
      if (now_ != nullptr) {
        // Nobody else adds to these, so there are none to miss in between.
        now_->before = done_.exchange(nullptr);
        done_ = now_;
      }
      now_ = next;
    }
    return now_ == nullptr ? nullptr : now_->held.get();
  }

 private:
  struct Node {
    Held held;
    Node* before = nullptr;
  };
  static void Free(Node* last) {
    while (last != nullptr) delete std::exchange(last, last->before);
  }

  std::atomic<Node*> next_{nullptr};
  std::atomic<Node*> done_{nullptr};  // The last of them.
  Node* now_ = nullptr;               // The audio thread's.
};

}  // namespace magpie

#endif
