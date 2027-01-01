#ifndef DOMAINS_MEDIA_LIBS_ENGINE_TURNS_H
#define DOMAINS_MEDIA_LIBS_ENGINE_TURNS_H

#include <atomic>
#include <limits>

namespace engine {

// Tells what the player does to a plug-in from what it does by itself, and one thing that they do
// from the next. `now` is in milliseconds. Any thread can say what happens, and none waits.
class Turns final {
 public:
  // What a plug-in says with no knob held, or of the same knob, belongs together if it is closer
  // than this.
  static constexpr double kApart = 500;

  // The player takes hold of a knob, and lets go.
  void Begin(int knob, double now) {
    if (held_++ == 0 && (knob_.exchange(knob) != knob || now - last_ >= kApart)) ++turn_;
    last_ = now;
  }
  void End(double now) {
    if (held_ == 0) return;  // That was before it settled.
    --held_;
    last_ = now;
  }

  // What it says has changed: a knob that no curve moves, or anything else.
  enum Sign { kKnob, kOther };
  // The plug-in says that it has changed. If nobody holds a knob that is the player's doing only if
  // its window is open.
  void Change(Sign sign, bool open, double now) {
    const bool held = held_ > 0;
    if (!held && (!open || now < settled_)) return;
    if (!held && now - last_ >= kApart) {
      ++turn_;
      knob_ = kNone;
    }
    last_ = now;
    sure_ = held || sign == kKnob || (left_ > 0 && sure_);
    left_ = 2;
  }
  // A curve has moved it, which some plug-ins say as if it were the player.
  void Moved(double now) { moved_ = now; }
  // Its settings have been restored, or its window opens or closes. No knob is held, and what it
  // says then is its own.
  void Settle(double now) {
    held_ = 0;
    left_ = 0;
    knob_ = kNone;
    last_ = kNever;
    settled_ = now + kApart;
  }

  // As its settings are taken: the turn that may have changed them, or 0. It is the same for the
  // two times after a change, as a plug-in can say so before the part of it that is saved has
  // changed.
  int Take(double now) {
    if (int left = left_; left <= 0 || !left_.compare_exchange_strong(left, left - 1)) return 0;
    return sure_ || now - moved_ >= kApart ? turn_.load() : 0;
  }

 private:
  static constexpr int kNone = -1;
  static constexpr double kNever = -std::numeric_limits<double>::infinity();

  std::atomic<int> turn_ = 0, held_ = 0, knob_ = kNone;
  std::atomic<double> last_ = kNever, moved_ = kNever, settled_ = kNever;
  std::atomic<int> left_ = 0;
  std::atomic<bool> sure_ = false;  // Whatever a curve does.
};

}  // namespace engine

#endif
