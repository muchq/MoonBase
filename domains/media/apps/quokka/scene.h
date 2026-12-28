#ifndef DOMAINS_MEDIA_APPS_QUOKKA_SCENE_H
#define DOMAINS_MEDIA_APPS_QUOKKA_SCENE_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <functional>
#include <optional>

#include "domains/media/libs/audio/dsp/limiter.h"
#include "domains/media/libs/audio/ui/backdrop.h"

namespace quokka {

// The levels since they were last looked at. One thread adds and another takes.
class Meter {
 public:
  void Add(const audio::LimiterLevels& levels);
  audio::LimiterLevels Take();

 private:
  std::atomic<float> out_{0.0f}, reduction_db_{0.0f};
};

// For the sign. All of them are in the public domain, and worded as they were published.
struct Quote {
  const char* words;  // Broken into lines that fit.
  const char* who;
};
inline constexpr std::array kQuotes{
    Quote{"Nothing succeeds\nlike excess.", "Oscar Wilde"},
    Quote{"I can resist\neverything except\ntemptation.", "Oscar Wilde"},
    Quote{"Can one desire\ntoo much of\na good thing?", "Shakespeare"},
    Quote{"Though she be\nbut little,\nshe is fierce.", "Shakespeare"},
    Quote{"Enough!\nor Too much.", "William Blake"},
    Quote{"The road of excess\nleads to the palace\nof wisdom.", "William Blake"},
    Quote{"Noise, n. A stench\nin the ear.", "Ambrose Bierce"},
};

// A quokka that fills an area, and minds being turned down.
void DrawQuokka(juce::Graphics& g, juce::Rectangle<float> area, float reduction_db,
                bool blink = false);

// A quokka under a beam. The beam is the ceiling, and the quokka's height is how
// loud the sound comes out. When it wants to be taller than the beam lets it, it
// is squashed: as wide as it is short of what it wanted. The creeper hanging from
// the beam is how far down the last few seconds were turned, to the same scale.
//
// Dragging the quokka sets the threshold, and dragging the beam the ceiling.
class Scene final : public juce::Component, private juce::Timer {
 public:
  // Called with what to tell the player, and with nothing once that is over.
  std::function<void(const juce::String&)> on_hint = [](const juce::String&) {};

  // All of these must outlive it.
  Scene(juce::AudioProcessorValueTreeState& state, Meter& meter, audio::look::Backdrop& backdrop);
  // Ends a drag that is still going.
  ~Scene() override;

  // Puts it on the sign. A new scene has one at random.
  void Say(const Quote& quote);
  static juce::Font SignLetters();
  static constexpr float kSignText = 136.0f;  // The room for a line of it.

  // Takes the levels and moves on by a frame.
  void timerCallback() override;

  // Where they are now, and how high a level is.
  juce::Rectangle<float> Quokka() const;
  juce::Rectangle<float> Beam() const;
  juce::Rectangle<float> Tag() const;
  float Height(float db) const;
  // What the tag says.
  juce::String Reduction() const;

 private:
  struct Handle {
    juce::RangedAudioParameter& parameter;
    juce::ParameterAttachment attachment;
    float direction;  // Of the parameter, as the mouse goes up.
  };

  // How far down the picture that much of a reduction reaches.
  float Drop(float db) const;
  Handle* Under(juce::Point<float> at);
  void Tell();
  bool hitTest(int x, int y) override;
  void mouseMove(const juce::MouseEvent& event) override;
  void mouseExit(const juce::MouseEvent& event) override;
  void mouseDown(const juce::MouseEvent& event) override;
  void mouseDrag(const juce::MouseEvent& event) override;
  void mouseUp(const juce::MouseEvent& event) override;
  void mouseDoubleClick(const juce::MouseEvent& event) override;

  void paint(juce::Graphics& g) override;
  void DrawShore(juce::Graphics& g) const;
  void DrawScale(juce::Graphics& g) const;
  void DrawCreeper(juce::Graphics& g) const;
  void DrawBeam(juce::Graphics& g) const;
  void DrawTag(juce::Graphics& g) const;
  void DrawSign(juce::Graphics& g) const;

  Meter& meter_;
  juce::StringArray quote_;  // A line each.
  juce::String who_;
  audio::look::Backdrop& backdrop_;
  Handle threshold_, ceiling_;
  Handle* over_ = nullptr;
  std::optional<float> start_;  // What was set as the drag began. Nothing between drags.

  float out_db_;                   // As shown: up at once, and down slowly.
  float reduction_db_ = 0.0f;      // The same.
  float worst_db_ = 0.0f;          // On the tag, for long enough to read.
  int worst_for_ = 0;              // Frames left of that.
  std::array<float, 150> past_{};  // Reductions, a frame each, the last one newest.
};

}  // namespace quokka

#endif
