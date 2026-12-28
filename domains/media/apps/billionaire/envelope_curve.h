#ifndef DOMAINS_MEDIA_APPS_BILLIONAIRE_ENVELOPE_CURVE_H
#define DOMAINS_MEDIA_APPS_BILLIONAIRE_ENVELOPE_CURVE_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <optional>
#include <vector>

#include "domains/media/apps/billionaire/patch.h"
#include "domains/media/libs/audio/ui/controls.h"

namespace billionaire {

// An operator's envelope, as a curve to drag into shape. Each stage is as wide as its
// knob is far round.
class EnvelopeCurve final : public audio::Control {
 public:
  // The top of the attack, where the decay ends, and where the release does. Dragging
  // the second up or down is the sustain.
  enum Handle { kAttack, kDecay, kRelease };

  EnvelopeCurve(juce::AudioProcessorValueTreeState& state, const id::Operator& ids, int width,
                juce::Colour colour);

  juce::Point<float> At(Handle handle) const;

  bool hitTest(int x, int y) override { return Under({x, y}).has_value(); }
  void mouseMove(const juce::MouseEvent& event) override;
  void mouseExit(const juce::MouseEvent& event) override;
  void mouseDown(const juce::MouseEvent& event) override;
  void mouseDrag(const juce::MouseEvent& event) override;
  void mouseUp(const juce::MouseEvent& event) override;
  void mouseDoubleClick(const juce::MouseEvent& event) override;
  void paintOverChildren(juce::Graphics& g) override;

 private:
  struct Stage {
    Stage(juce::AudioProcessorValueTreeState& state, const char* id, EnvelopeCurve& curve)
        : parameter(*state.getParameter(id)),
          attachment(parameter, [&curve](float) { curve.repaint(); }) {}

    juce::RangedAudioParameter& parameter;
    juce::ParameterAttachment attachment;
  };

  void DrawReading(juce::Graphics& g, juce::Rectangle<int> area) override;
  juce::Rectangle<float> Area() const;
  std::optional<Handle> Under(juce::Point<int> at) const;
  // What a handle moves.
  std::vector<Stage*> Moved(Handle handle);
  void Set(Stage& stage, float along);

  Stage attack_, decay_, sustain_, release_;
  const juce::Colour colour_;
  std::optional<Handle> over_;  // Or held.
  juce::Point<float> grip_;     // From where the mouse holds the handle to its middle.
};

}  // namespace billionaire

#endif
