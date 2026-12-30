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
    delete done_.load();
    delete now_;
  }

  // From any thread but that one, and one at a time.
  void Give(Held thing) {
    delete next_.exchange(new Held(std::move(thing)));
    // After that, so that it can be taken.
    delete done_.exchange(nullptr);
  }

  // The last one given, on the audio thread. Good until it next asks. Null if there is none.
  const T* Take() {
    if (done_.load() == nullptr) {
      if (Held* const next = next_.exchange(nullptr)) {
        done_ = now_;
        now_ = next;
      }
    }
    return now_ == nullptr ? nullptr : now_->get();
  }

 private:
  std::atomic<Held*> next_{nullptr}, done_{nullptr};
  Held* now_ = nullptr;  // The audio thread's.
};

}  // namespace magpie

#endif
