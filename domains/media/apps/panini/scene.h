#ifndef DOMAINS_MEDIA_APPS_PANINI_SCENE_H
#define DOMAINS_MEDIA_APPS_PANINI_SCENE_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "domains/media/apps/panini/parameters.h"
#include "domains/media/libs/audio/dsp/equalizer.h"
#include "domains/media/libs/audio/dsp/spectrum.h"
#include "domains/media/libs/audio/ui/backdrop.h"

namespace panini {

// The curve of what the filters do, over the spectrum of what comes out, with a point on it for
// each band. The one under the mouse shows what it does by itself, and how wide it is if it is a
// bell. One that is off is hollow, and is where it would be if it were on.
//
// Once one is set to the mid or the side, there is a line for each of those, dashed for the
// side, and every point is on its own. One on both is on the mid's.
//
// The curve moves with the bands that have a range, and their points stay where they rest. A
// line from each goes as far as its band can.
//
// Dragging one moves its band, and scrolling over it sets the width.
class Scene final : public juce::Component, private juce::Timer {
 public:
  static constexpr float kMostDb = 24.0f;  // Up or down, in the picture.
  static constexpr float kPoint = 16.0f;   // Across.

  // Called with what to tell the player, and with nothing once that is over.
  std::function<void(const juce::String&)> on_hint = [](const juce::String&) {};
  // Called when the track turns out to be mono, or not to be any more. It starts as stereo.
  std::function<void(bool)> on_mono = [](bool) {};

  // All of these must outlive it.
  Scene(juce::AudioProcessorValueTreeState& state, const audio::Recent& recent, const Moves& moves,
        audio::look::Backdrop& backdrop);
  // Ends a drag that is still going.
  ~Scene() override;

  // Takes the sound and moves on by a frame.
  void timerCallback() override;

  // Where each frequency and level is, and how high the curve is there.
  float X(float hz) const;
  float Hz(float x) const;
  float Y(float db) const;
  // As it is just now, with what each band has moved.
  float CurveDb(audio::StereoPart part, float hz) const { return curve_.Db(part, hz); }
  // Whether the mid and the side each have a line.
  bool split() const;
  // In dB of the spectrum.
  float SpectrumY(float db) const;
  // Where a band's point is.
  juce::Point<float> At(size_t band) const;
  const audio::Spectrum& spectrum() const { return spectrum_; }

 private:
  struct Band {
    juce::RangedAudioParameter &freq, &gain, &width, &range;
    juce::ParameterAttachment set_freq, set_gain, set_width, set_range;
  };
  static constexpr float kGone = 0.2f;  // Seconds, which is longer than between any blocks.

  // What was there as it began, and stays so whatever a host changes meanwhile.
  struct Drag {
    float hz;
    float height_db;  // Of the band's gain, or of the corner of a cut.
    audio::BandShape shape;
  };

  // As they are heard: nothing in mono is on the side.
  audio::EqualizerSettings Heard() const;
  // Which line its point is on.
  audio::StereoPart LineOf(size_t band) const;
  // With what each band has moved.
  audio::EqualizerSettings Now() const;
  // Sees how far the bands have moved.
  void Follow();
  // The curve is worked out again only when something has changed.
  void Refresh();
  // Ends a drag, if there is one.
  void LetGo();
  float SampleRate() const;
  std::optional<size_t> Under(juce::Point<float> at) const;
  void Tell();
  void resized() override { lines_ = {}; }
  // The outline of its stroke.
  const juce::Path& Line(audio::StereoPart part);
  bool hitTest(int x, int y) override;
  void mouseMove(const juce::MouseEvent& event) override;
  void mouseExit(const juce::MouseEvent& event) override;
  void mouseDown(const juce::MouseEvent& event) override;
  void mouseDrag(const juce::MouseEvent& event) override;
  void mouseUp(const juce::MouseEvent& event) override;
  void mouseDoubleClick(const juce::MouseEvent& event) override;
  void mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel) override;

  void paint(juce::Graphics& g) override;
  void DrawSpectrum(juce::Graphics& g) const;
  void DrawScale(juce::Graphics& g) const;
  void DrawLines(juce::Graphics& g);
  void DrawNames(juce::Graphics& g) const;
  void DrawReach(juce::Graphics& g, size_t band) const;
  void DrawPoint(juce::Graphics& g, size_t band) const;
  void DrawWidth(juce::Graphics& g, size_t band) const;
  void DrawRange(juce::Graphics& g, size_t band) const;

  const juce::AudioProcessorValueTreeState& state_;
  const SettingsReader reader_;
  const audio::Recent& recent_;
  const Moves& moves_;
  audio::look::Backdrop& backdrop_;
  std::vector<std::unique_ptr<Band>> bands_;
  std::vector<std::unique_ptr<juce::ParameterAttachment>> others_;

  audio::EqualizerSettings settings_;
  float sample_rate_;
  std::array<float, audio::EqualizerSettings::kBands> moved_{};
  std::uint32_t count_;  // Of what was played,
  float since_ = kGone;  // and seconds without any more.
  audio::EqualizerCurve curve_, rest_;
  audio::EqualizerCurve all_on_;     // As it is, if every band were.
  std::array<juce::Path, 2> lines_;  // By StereoPart.
  bool mono_ = false;
  audio::Spectrum spectrum_;

  std::optional<size_t> over_;
  std::optional<Drag> drag_;  // Nothing between drags.
};

}  // namespace panini

#endif
