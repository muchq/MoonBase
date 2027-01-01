#ifndef DOMAINS_MEDIA_LIBS_AUDIO_UI_ABOUT_H
#define DOMAINS_MEDIA_LIBS_AUDIO_UI_ABOUT_H

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <future>
#include <memory>
#include <thread>
#include <vector>

#include "domains/media/libs/audio/ui/poster.h"
#include "domains/media/libs/audio/ui/reader.h"
#include "domains/media/libs/audio/ui/sheet.h"

namespace audio {

inline constexpr const char* kSource = "https://github.com/muchq/MoonBase";

// What one is about. Everything but the name can be empty.
struct Subject {
  juce::String name;
  juce::String detail;  // The version, the format and the maker.
  juce::String text;    // As PassagesOf reads it.
  // More to do, each with an ID and the words on its key.
  struct Link {
    juce::String id, words;
    std::function<void()> act;
  };
  std::vector<Link> links = {};
};

// Which plug-in or app this is, which version of it, and what there is to read about it, beside its
// poster. A click on the poster does something.
class About final : public Sheet, private juce::Timer {
 public:
  // The keys do whatever `licenses` and `browse` do.
  About(Subject subject, look::Backdrop& backdrop, Poster poster, std::function<void()> licenses,
        std::function<void(const juce::URL&)> browse);

  ~About() override { Wait(); }

  // In place of the subject's.
  void SetText(const juce::String& text) { text_.Read(PassagesOf(text)); }

  const juce::String& Detail() const { return subject_.detail; }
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

  const Subject subject_;
  const Poster poster_;
  Reader text_;
  Key licenses_, source_;
  std::vector<std::unique_ptr<Key>> links_;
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
