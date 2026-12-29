#ifndef DOMAINS_MEDIA_APPS_TOASTY_SCENE_H
#define DOMAINS_MEDIA_APPS_TOASTY_SCENE_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <optional>

#include "domains/media/apps/toasty/parameters.h"
#include "domains/media/libs/audio/dsp/most.h"
#include "domains/media/libs/audio/ui/backdrop.h"
#include "domains/media/libs/audio/ui/draggable.h"

namespace toasty {

// How high the sound went in since it was last looked at, and if it is bypassed. One thread
// adds and another takes.
class Meter {
 public:
  void Add(float peak, bool bypassed) {
    peak_.Add(peak);
    bypassed_ = bypassed;
    added_ = true;
  }
  // Nothing, if nothing was added.
  std::optional<float> Take() {
    if (!added_.exchange(false)) return std::nullopt;
    return peak_.Take();
  }
  bool bypassed() const { return bypassed_; }

 private:
  audio::Most peak_;
  std::atomic<bool> added_{false}, bypassed_{false};
};

inline const juce::Colour kEnamel{0xffbf2f1b};  // Of the toaster, and all that the player sets.

juce::Path SlicePath(juce::Rectangle<float> area);
// `burnt` goes from 0 for bread to 1 for charcoal.
void DrawSlice(juce::Graphics& g, juce::Rectangle<float> area, float burnt);
// Its enamel body, without anything on it.
void DrawBody(juce::Graphics& g, juce::Rectangle<float> area, float corner);
// What its lever ends in.
void DrawLever(juce::Graphics& g, juce::Rectangle<float> area, juce::Colour face);

// A toaster with a glass front, and beside it a wave. On the slice is the curve that each
// height of the wave goes through, heavier where the sound now reaches. The slice browns as the
// sound is pushed harder. The wave is a pure tone as loud as the sound, before and after.
// Bypassed, nothing is toasted and the wave comes out as it went in.
//
// Dragging the lever sets the drive.
class Scene final : public audio::Draggable, private juce::Timer {
 public:
  // All of these must outlive it.
  Scene(juce::AudioProcessorValueTreeState& state, Meter& meter, audio::look::Backdrop& backdrop);

  // Takes the level and moves on by a frame.
  void timerCallback() override;

  // Where things are now.
  juce::Rectangle<float> Slice() const;
  juce::Rectangle<float> Lever() const;
  juce::Rectangle<float> Waves() const;
  // On the curve, for a height of the wave from -1 to 1, and with how far the sound reaches.
  juce::Point<float> OnCurve(float in) const;
  float Reach() const;
  // On the waves, `along` from 0 to 1, going in and coming out.
  juce::Point<float> GoesIn(float along) const;
  juce::Point<float> ComesOut(float along) const;
  // From 0 to 1.
  float Burnt() const;
  // What the waves are, under them.
  struct Key {
    const char* words;
    juce::Colour colour;
    float thick;
    juce::Rectangle<float> area;  // Of the words.
  };
  std::array<Key, 2> Keys() const;

 private:
  // The tone in the picture, and how to draw it.
  struct Tone {
    audio::OverdriveCurve curve;
    float peak, mix;
    float scale = 1.0f;  // Points for a wave as high as 1.
    float In(float along) const;
    float Out(float along) const;
  };
  Tone Now() const;
  juce::Point<float> On(const audio::OverdriveCurve& curve, float in) const;
  juce::Point<float> OnWaves(float along, float height) const;
  juce::Rectangle<float> Slot() const;
  Handle* Under(juce::Point<float> at) override;

  void paint(juce::Graphics& g) override;
  void DrawToaster(juce::Graphics& g) const;
  void DrawCurve(juce::Graphics& g, const Tone& tone) const;
  void DrawSlot(juce::Graphics& g) const;
  void DrawWaves(juce::Graphics& g, const Tone& tone) const;

  const SettingsReader reader_;
  Meter& meter_;
  audio::look::Backdrop& backdrop_;
  Handle& drive_;
  juce::ParameterAttachment shape_, mix_;

  float level_db_;     // As shown: up at once, and down slowly.
  float last_ = 0.0f;  // What the meter last said.
  int waited_ = 0;     // Frames since that was new.
  bool bypassed_ = false;
};

}  // namespace toasty

#endif
