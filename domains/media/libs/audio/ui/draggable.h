#ifndef DOMAINS_MEDIA_LIBS_AUDIO_UI_DRAGGABLE_H
#define DOMAINS_MEDIA_LIBS_AUDIO_UI_DRAGGABLE_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace audio {

// A picture with parts to drag, up and down or across, each of which sets a parameter. A
// double-click puts it back. The rest of the picture leaves the mouse alone.
class Draggable : public juce::Component {
 public:
  // Called with what to tell the player, and with nothing once that is over.
  std::function<void(const juce::String&)> on_hint = [](const juce::String&) {};

  // Ends a drag that is still going.
  ~Draggable() override;

 protected:
  enum class Way { kUp, kAcross };
  // Where a drag has got to, from what was set as it began and how far up the mouse is, or
  // how far to the right.
  using Dragged = std::function<float(float start, float moved)>;
  struct Handle {
    float Value() const { return parameter.convertFrom0to1(parameter.getValue()); }

    juce::RangedAudioParameter& parameter;
    juce::ParameterAttachment attachment;
    Dragged dragged;
    Way way;
  };
  // The parameter must outlive this, which is drawn again whenever it changes.
  Handle& AddHandle(juce::RangedAudioParameter& parameter, Dragged dragged, Way way = Way::kUp);

  // The one at a point, or null.
  virtual Handle* Under(juce::Point<float> at) = 0;
  // The one that the mouse is over, or drags.
  const Handle* over() const { return over_; }

 private:
  void Tell();
  bool hitTest(int x, int y) override;
  void mouseMove(const juce::MouseEvent& event) override;
  void mouseExit(const juce::MouseEvent& event) override;
  void mouseDown(const juce::MouseEvent& event) override;
  void mouseDrag(const juce::MouseEvent& event) override;
  void mouseUp(const juce::MouseEvent& event) override;
  void mouseDoubleClick(const juce::MouseEvent& event) override;

  std::vector<std::unique_ptr<Handle>> handles_;
  Handle* over_ = nullptr;
  std::optional<float> start_;  // What was set as the drag began. Nothing between drags.
};

}  // namespace audio

#endif
