#ifndef DOMAINS_MEDIA_APPS_MAGPIE_SCENE_H
#define DOMAINS_MEDIA_APPS_MAGPIE_SCENE_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <vector>

#include "domains/media/apps/magpie/deck.h"
#include "domains/media/libs/audio/ui/backdrop.h"
#include "domains/media/libs/audio/ui/draggable.h"

namespace magpie {

// The recording as a wave, brightest where it plays. Its markers can be dragged: the start and the
// end by their upper halves, and where a loop goes back to by its lower one. A magpie walks along
// it with the last note struck, and waits at the start.
class Scene final : public audio::Draggable, private juce::Timer {
 public:
  // All of these must outlive it.
  Scene(juce::AudioProcessorValueTreeState& state, const Deck& deck,
        audio::look::Backdrop& backdrop, juce::Colour wave);

  // Catches up with the deck.
  void timerCallback() override;
  // Something went wrong, until another recording is there.
  void Say(const juce::String& problem);
  // A file is held over the window.
  void Offer(bool held);

  // The words underneath.
  juce::String Title() const;
  // Where a place in the recording is, from 0 to 1.
  float Across(float place) const;
  // Between the bird's feet.
  juce::Point<float> Feet() const;

 private:
  static constexpr int kFramesPerSecond = 30;

  bool looped() const { return loop_ >= 0.5f; }
  // Where the wave goes.
  juce::Rectangle<float> Field() const;
  // How far it reaches either way at each point across, 0..1.
  void Measure();
  Handle* Under(juce::Point<float> at) override;

  void resized() override;
  void paint(juce::Graphics& g) override;
  void DrawWave(juce::Graphics& g) const;
  void DrawMarker(juce::Graphics& g, const Handle& marker, juce::Colour colour, bool upper) const;

  const Deck& deck_;
  audio::look::Backdrop& backdrop_;
  const juce::Colour wave_;
  Handle &start_, &end_, &loop_start_;
  float loop_ = 0.0f;
  juce::ParameterAttachment looping_;

  Deck::Loaded loaded_;
  juce::String problem_;
  bool offered_ = false;
  std::vector<float> reach_;
  float place_ = -1.0f;
};

}  // namespace magpie

#endif
