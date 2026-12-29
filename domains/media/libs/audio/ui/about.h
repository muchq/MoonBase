#ifndef DOMAINS_MEDIA_LIBS_AUDIO_UI_ABOUT_H
#define DOMAINS_MEDIA_LIBS_AUDIO_UI_ABOUT_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <future>
#include <thread>

#include "domains/media/libs/audio/ui/poster.h"
#include "domains/media/libs/audio/ui/reader.h"
#include "domains/media/libs/audio/ui/sheet.h"

namespace audio {

inline constexpr const char* kSource = "https://github.com/muchq/MoonBase";

// Which plug-in this is, which version of it, and what changed in each, beside its poster. A click
// on the poster does something.
class About final : public Sheet, private juce::Timer {
 public:
  // The keys do whatever `licenses` and `browse` do.
  About(const juce::AudioProcessor& plugin, look::Backdrop& backdrop, Poster poster,
        std::function<void()> licenses, std::function<void(const juce::URL&)> browse);

  ~About() override { Wait(); }

  juce::String Detail() const;  // The version, the format and the maker.
  const juce::String& line() const { return poster_.line; }

  // Shows it as it is then, until the next frame.
  void Set(const Moment& moment);
  const Moment& moment() const { return moment_; }

  // Where the words go.
  float name_size() const { return name_size_; }
  juce::Rectangle<int> name_area() const { return name_; }
  juce::Rectangle<int> line_area() const { return line_; }
  juce::Rectangle<int> detail_area() const { return detail_; }

  // Whether it is worth moving: not when minimised, hidden or taken out of its window.
  std::function<bool()> seen = [this] {
    const auto* const peer = getPeer();
    return peer != nullptr && isShowing() && peer->isShowing();
  };

  bool words = true;  // Whether to draw them, or only what they go on.

  void mouseDown(const juce::MouseEvent& event) override;
  void mouseMove(const juce::MouseEvent& event) override;
  void parentHierarchyChanged() override;
  // Puts up the next frame, if it is ready, and starts the one after.
  void timerCallback() override;

 private:
  void Arrange(juce::Rectangle<int> area, look::Backdrop::Layout& layout) override;
  void DrawWords(juce::Graphics& g) override;
  juce::Image Frame(const Moment& moment) const;
  void Wait();  // For a frame being drawn, and forgets it.

  const juce::AudioProcessor& plugin_;
  const Poster poster_;
  Reader changes_;
  Key licenses_, source_;
  juce::Rectangle<int> name_, line_, detail_;
  float name_size_ = 0.0f;
  Moment moment_;
  juce::Point<float> mouse_;  // Which the lean follows.
  double last_ms_ = 0.0;
  double rest_until_ms_ = 0.0;
  // Drawn on a thread of its own, as a host's windows all share this one. It is joined, not only
  // waited for: a host can unload the plug-in as soon as this is gone, and std::async's outlives
  // it.
  struct Drawn {
    juce::Image picture;
    double took_ms;
  };
  std::future<Drawn> next_;
  std::thread drawing_;
};

}  // namespace audio

#endif
