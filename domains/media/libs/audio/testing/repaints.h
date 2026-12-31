#ifndef DOMAINS_MEDIA_LIBS_AUDIO_TESTING_REPAINTS_H
#define DOMAINS_MEDIA_LIBS_AUDIO_TESTING_REPAINTS_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <chrono>
#include <thread>

namespace audio::testing {

// Counts how often all of a component is asked to draw itself again.
class Repaints {
 public:
  explicit Repaints(juce::Component& of) : of_(of) {
    of.setVisible(true);
    of.setCachedComponentImage(new Count(count_));  // Which it deletes.
    count_ = 0;
  }
  ~Repaints() { of_.setCachedComponentImage(nullptr); }

  int count() const { return count_; }
  // Whether there is one before long.
  bool Come() {
    const int before = count_;
    for (int i = 0; i < 1000 && count_ == before; ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
      juce::Timer::callPendingTimersSynchronously();
    }
    return count_ > before;
  }

 private:
  struct Count final : juce::CachedComponentImage {
    explicit Count(int& of) : count(of) {}
    void paint(juce::Graphics&) override {}
    bool invalidateAll() override { return ++count, true; }
    bool invalidate(const juce::Rectangle<int>&) override { return true; }
    void releaseResources() override {}
    int& count;
  };

  juce::Component& of_;
  int count_ = 0;
};

}  // namespace audio::testing

#endif
