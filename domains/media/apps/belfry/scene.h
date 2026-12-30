#ifndef DOMAINS_MEDIA_APPS_BELFRY_SCENE_H
#define DOMAINS_MEDIA_APPS_BELFRY_SCENE_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <cstddef>
#include <optional>
#include <vector>

#include "domains/media/apps/belfry/parameters.h"
#include "domains/media/libs/audio/dsp/most.h"
#include "domains/media/libs/audio/ui/backdrop.h"
#include "domains/media/libs/audio/ui/draggable.h"
#include "domains/media/libs/audio/ui/poster.h"

namespace belfry {

// How loud the sound went in since it was last looked at. One thread adds and another takes.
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

// Looking out of the belfry at dusk. Time goes from left to right, closer together the longer
// it is. The tail is a flock that leaves the bell and gets smaller as it fades, on its way to the
// moon, which is where it is 60 dB down. Sound swings the bell, and the bats that it has got to
// beat their wings. Small bats are the highs, so damping keeps them from getting far.
//
// Dragging the bell sets the size, and the moon the decay.
class Scene final : public audio::Draggable, private juce::Timer {
 public:
  // All of these must outlive it.
  Scene(juce::AudioProcessorValueTreeState& state, Meter& meter, audio::look::Backdrop& backdrop,
        const juce::Image& moon);

  // Takes what came in and moves on by a frame.
  void timerCallback() override;

  struct Bat {
    juce::Point<float> at;
    float size;     // From tip to tip.
    float seconds;  // After the sound itself.
    float level;    // Of the tail there, as a gain.
    float beat;     // How far its wings are up, from -1 to 1.
    bool high;      // One of the small ones.
    bool flies;     // Up and away.
  };
  std::vector<Bat> Flock() const;
  juce::Rectangle<float> Bell() const;
  juce::Rectangle<float> Moon() const;
  // Where a time is, and the other way.
  float Across(float seconds) const;
  float SecondsAt(float x) const;
  // How awake a bat is, 0..1: how loud what has got to it is.
  float Awake(const Bat& bat) const;

  // How far round the bell is, in radians.
  float Swing() const;

  // The words underneath.
  juce::String Tower() const;
  juce::String Fades() const;

 private:
  static constexpr int kFramesPerSecond = 30;
  // As far as the last bat.
  static constexpr int kFrames =
      static_cast<int>(kFramesPerSecond *
                       (audio::Reverb::kLongest + audio::Reverb::kLongestPreDelay)) +
      2;

  // Whether any bat could be.
  bool AnyAwake() const;
  float Horizon() const;
  Handle* Under(juce::Point<float> at) override;

  void paint(juce::Graphics& g) override;
  void DrawTown(juce::Graphics& g) const;
  void DrawTower(juce::Graphics& g);
  void DrawFlock(juce::Graphics& g) const;
  void DrawWords(juce::Graphics& g) const;

  const SettingsReader reader_;
  Meter& meter_;
  audio::look::Backdrop& backdrop_;
  const juce::Image& moon_;
  Handle &size_, &decay_;
  juce::ParameterAttachment pre_delay_, damping_, flutter_, bats_, width_;

  // Kept, as large ones are slow to make.
  audio::Halo moonlight_, under_bell_;

  int frame_ = 0;  // Of those with anything moving.
  bool moving_ = false;
  float last_ = 0.0f;
  int waited_ = 0;                     // Frames since that was new.
  float ringing_ = 0.0f;               // How hard the bell swings, 0..1.
  std::array<float, kFrames> past_{};  // What came in, the newest first.
};

}  // namespace belfry

#endif
