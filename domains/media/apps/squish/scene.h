#ifndef DOMAINS_MEDIA_APPS_SQUISH_SCENE_H
#define DOMAINS_MEDIA_APPS_SQUISH_SCENE_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <optional>

#include "domains/media/apps/squish/parameters.h"
#include "domains/media/libs/audio/dsp/compressor.h"
#include "domains/media/libs/audio/dsp/most.h"
#include "domains/media/libs/audio/ui/backdrop.h"
#include "domains/media/libs/audio/ui/draggable.h"
#include "domains/media/libs/audio/ui/reduction_tag.h"

namespace squish {

// The levels since they were last looked at. One thread adds and another takes.
class Meter {
 public:
  void Add(const audio::CompressorLevels& levels, bool sidechain);
  // Nothing, if nothing was added.
  std::optional<audio::CompressorLevels> Take();
  // Whether the host had a sidechain for it at last.
  bool sidechain() const { return sidechain_; }

 private:
  audio::Most heard_, out_, reduction_db_;
  std::atomic<bool> added_{false}, sidechain_{false};
};

// The jelly's colours, for whatever stands beside it.
inline const juce::Colour kPlum{0xff3b1024};
inline const juce::Colour kJam{0xffc2184b};
inline const juce::Colour kIcing{0xfff7a8c8};
inline const juce::Colour kCustard{0xfff6c95c};
inline const juce::Colour kCream{0xfffaf0e3};

struct Mood {
  float squash = 0.0f;  // 0 to 1, for how much it minds.
  float wobble = 0.0f;  // How far its top leans, as a part of its width.
  bool blink = false;
};
// A jelly with a cherry on it that fills an area.
void DrawJelly(juce::Graphics& g, juce::Rectangle<float> area, const Mood& mood);
// Checks that are only just there.
void DrawGingham(juce::Graphics& g, juce::Rectangle<float> area, float check);

// Levels over the last five seconds, and beside them, the curve that turns them down. Both
// go by the scale between them. Custard is what it listens to, jam is what comes out, and
// icing drips from the top as far as it is turned down. The jelly on the curve is the sound
// now, squashed by as much.
//
// Dragging the line across the levels sets the threshold, and the end of the curve the ratio.
class Scene final : public audio::Draggable, private juce::Timer {
 public:
  // All of these must outlive it.
  Scene(juce::AudioProcessorValueTreeState& state, Meter& meter, audio::look::Backdrop& backdrop);

  // Takes the levels and moves on by a frame.
  void timerCallback() override;

  // Where things are now, and how high a level is.
  float Height(float db) const;
  juce::Rectangle<float> History() const;
  juce::Rectangle<float> Curve() const;
  juce::Rectangle<float> Line() const;
  juce::Rectangle<float> Bead() const;
  juce::Rectangle<float> Jelly() const;
  // On the curve, for a level that comes in.
  juce::Point<float> At(float in_db) const;

  // What the tag and the key under the levels say.
  juce::String Reduction() const { return tag_.Text(); }
  juce::String Hears() const;
  static juce::Font Letters() { return audio::look::Type(); }
  juce::Rectangle<float> HearsArea() const;

 private:
  static constexpr int kFrames = 150;
  struct Frame {
    float heard_db, out_db, reduction_db;
    bool operator==(const Frame&) const = default;
  };

  // How far down the picture that much of a reduction reaches.
  float Drop(float db) const { return Height(-db) - Height(0.0f); }
  float Ratio(float start, float up) const;
  Handle* Under(juce::Point<float> at) override;

  void paint(juce::Graphics& g) override;
  void DrawScale(juce::Graphics& g) const;
  void DrawLevel(juce::Graphics& g, float Frame::*level, juce::Colour colour) const;
  void DrawIcing(juce::Graphics& g) const;
  void DrawHeard(juce::Graphics& g) const;
  juce::Path Top(float Frame::*level) const;
  void DrawLine(juce::Graphics& g) const;
  void DrawCurve(juce::Graphics& g) const;
  void DrawTag(juce::Graphics& g) const;
  void DrawKey(juce::Graphics& g) const;

  const SettingsReader reader_;
  Meter& meter_;
  audio::look::Backdrop& backdrop_;
  Handle &threshold_, &ratio_;
  juce::ParameterAttachment knee_, sidechain_;

  Frame now_;  // As shown on the curve: up at once, and down slowly.
  audio::ReductionTag tag_;
  audio::CompressorLevels last_;
  int waited_ = 0;  // Frames since that was new.
  bool connected_ = false;
  int silent_for_;                     // Frames since it last heard anything.
  std::array<Frame, kFrames> past_{};  // The last one newest.
};

}  // namespace squish

#endif
