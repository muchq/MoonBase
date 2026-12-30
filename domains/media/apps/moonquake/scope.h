#ifndef DOMAINS_MEDIA_APPS_MOONQUAKE_SCOPE_H
#define DOMAINS_MEDIA_APPS_MOONQUAKE_SCOPE_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "domains/media/apps/moonquake/kick.h"
#include "domains/media/apps/moonquake/parameters.h"

namespace moonquake {

// The last hit, written as it plays.
struct Struck {
  std::atomic<int> note{kRoot};
  std::atomic<float> velocity{1.0f};
  std::atomic<float> seconds{-1.0f};  // Since it was struck, or negative once it is over.

  Hit hit() const { return {note, velocity}; }
};

struct Inks {
  juce::Colour paper;
  juce::Colour line;  // Ruled on it.
  juce::Colour text;
  juce::Colour trace;  // The kick, and the part of it with the click.
  juce::Colour click;
  juce::Colour pitch;
  juce::Colour loudness;
};

// A seismograph's paper, with the kick on it as the last hit plays: not a sketch, but the
// samples. The curves over it are its pitch, from 20 Hz to 16 kHz, and how far the body
// swings. Dragging their corners sets the knobs.
class Scope final : public juce::Component, private juce::Timer {
 public:
  enum Corner { kDrop, kDropBend, kLanding, kTail, kPeak, kDecayBend, kEnd, kDip, kStart, kRisen };
  static constexpr int kCorners = 10;

  // Called with what to tell the player, and with nothing once that is over.
  std::function<void(const juce::String&)> on_hint = [](const juce::String&) {};

  // `struck` must outlive it.
  Scope(juce::AudioProcessorValueTreeState& state, const Struck& struck, const Inks& inks);
  ~Scope() override;

  juce::Point<float> At(Corner corner) const;
  // How long the paper is. Time goes as the square of how far across it is, for the front of the
  // kick to have room. It is only as long as the kick needs, in steps, and keeps
  // still while a corner is held.
  float seconds() const;
  // The least and the most of the sound at each point across, from `kMargin`.
  std::vector<juce::Range<float>> Trace() const;

  // The pitch where it starts, lands and ends, beside those corners. One that would
  // cover another is left out.
  struct Tag {
    juce::String text;
    juce::Rectangle<int> area;
  };
  std::vector<Tag> Tags() const;

  static constexpr int kMargin = 16;
  static constexpr int kRuler = 24;  // Along the bottom, for the times.

  bool hitTest(int x, int y) override;
  void mouseMove(const juce::MouseEvent& event) override;
  void mouseExit(const juce::MouseEvent& event) override;
  void mouseDown(const juce::MouseEvent& event) override;
  void mouseDrag(const juce::MouseEvent& event) override;
  void mouseUp(const juce::MouseEvent& event) override;
  void mouseDoubleClick(const juce::MouseEvent& event) override;
  void paint(juce::Graphics& g) override;

 private:
  // What the trace is of.
  struct Played {
    Patch patch;
    Hit hit;
    float seconds;
    bool operator==(const Played&) const = default;
  };
  // A knob that a corner moves.
  struct Setting {
    juce::RangedAudioParameter& parameter;
    float Patch::*value;
    juce::ParameterAttachment attachment;
  };
  struct Moves {
    Setting* across;  // Or null.
    Setting* up;
  };

  void timerCallback() override;
  Moves MovedBy(Corner corner) const;
  std::optional<Corner> Under(juce::Point<int> at) const;
  // Sets one of them to whatever brings the corner to `target`, along one axis.
  void Bring(Corner corner, Setting* setting, float juce::Point<float>::*axis, float target);
  void Tell();
  void LetGo();

  juce::Rectangle<float> Plot() const;
  float Across(float seconds) const;
  float When(float across) const;  // The other way.
  float Pitch(float hz) const;     // How far down.
  float Swing(float level) const;  // The same, for a sample.
  juce::Point<float> Place(Corner corner, const Patch& patch) const;
  void DrawRuler(juce::Graphics& g) const;
  std::vector<juce::Range<float>> Play(const Played& what) const;
  void DrawTrace(juce::Graphics& g, const Patch& patch) const;
  void DrawCurves(juce::Graphics& g, const Patch& patch) const;

  const PatchReader reader_;
  const Struck& struck_;
  const Inks inks_;
  std::vector<std::unique_ptr<Setting>> settings_;
  std::optional<Corner> over_;  // The one under the mouse, or held.
  // While a corner is dragged. Any other pointer has to wait.
  struct Held {
    Corner corner;
    juce::MouseInputSource by;
    juce::Point<float> grip;  // From where the pointer holds the corner to its middle.
    float seconds;            // The paper's.
  };
  std::optional<Held> held_;
  // The trace at full level. Playing it takes long enough to only do when it
  // would come out different.
  Played Now() const;
  std::optional<Played> played_;
  std::vector<juce::Range<float>> trace_;
  // What the timer last saw.
  Played seen_;
  float seen_seconds_ = -1.0f;
};

}  // namespace moonquake

#endif
