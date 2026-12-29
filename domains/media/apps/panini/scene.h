#ifndef DOMAINS_MEDIA_APPS_PANINI_SCENE_H
#define DOMAINS_MEDIA_APPS_PANINI_SCENE_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "domains/media/apps/panini/parameters.h"
#include "domains/media/libs/audio/dsp/equalizer.h"
#include "domains/media/libs/audio/dsp/spectrum.h"
#include "domains/media/libs/audio/ui/backdrop.h"

namespace panini {

// Melted cheese pulled between the halves of a panini, as high at each frequency as the
// filters make it, with something on it for each band. A wide band has a fat one, one that
// is off a sleeping one, and one with something to hear at its frequency sings. The flames
// are the spectrum.
//
// Dragging one moves its band, and scrolling over it sets the width.
class Scene final : public juce::Component, private juce::Timer {
 public:
  static constexpr float kMostDb = 24.0f;  // Up or down, in the picture.
  static constexpr float kFood = 46.0f;    // Its height.

  // Called with what to tell the player, and with nothing once that is over.
  std::function<void(const juce::String&)> on_hint = [](const juce::String&) {};

  // All of these must outlive it.
  Scene(juce::AudioProcessorValueTreeState& state, const audio::Recent& recent,
        audio::look::Backdrop& backdrop);
  // Ends a drag that is still going.
  ~Scene() override;

  // Takes the sound and moves on by a frame.
  void timerCallback() override;

  // Where each frequency and level is, and how high the cheese is there.
  float X(float hz) const;
  float Hz(float x) const;
  float Y(float db) const;
  float CheeseDb(float hz) const { return curve_.Db(hz); }
  // Of the flames, in dB of the spectrum.
  float FlameY(float db) const;
  // Where a band's food sits.
  juce::Point<float> Foot(size_t band) const;
  float Song(size_t band) const { return songs_[band]; }

 private:
  struct Band {
    juce::RangedAudioParameter &freq, &gain, &width;
    juce::ParameterAttachment set_freq, set_gain, set_width;
  };
  // What was there as it began, and stays so whatever a host changes meanwhile.
  struct Drag {
    float hz;
    float height_db;  // Of the band's gain, or of the corner of a cut.
    audio::BandShape shape;
  };

  // The cheese is worked out again only when something has changed.
  void Refresh();
  // Ends a drag, if there is one.
  void LetGo();
  float SampleRate() const;
  std::optional<size_t> Under(juce::Point<float> at) const;
  void Tell();
  void resized() override { cheese_.clear(); }
  juce::Path Cheese();
  bool hitTest(int x, int y) override;
  void mouseMove(const juce::MouseEvent& event) override;
  void mouseExit(const juce::MouseEvent& event) override;
  void mouseDown(const juce::MouseEvent& event) override;
  void mouseDrag(const juce::MouseEvent& event) override;
  void mouseUp(const juce::MouseEvent& event) override;
  void mouseDoubleClick(const juce::MouseEvent& event) override;
  void mouseWheelMove(const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel) override;

  void paint(juce::Graphics& g) override;
  void DrawFlames(juce::Graphics& g) const;
  void DrawScale(juce::Graphics& g) const;
  void DrawBreads(juce::Graphics& g) const;
  void DrawReach(juce::Graphics& g, size_t band) const;

  const juce::AudioProcessorValueTreeState& state_;
  const SettingsReader reader_;
  const audio::Recent& recent_;
  audio::look::Backdrop& backdrop_;
  std::vector<std::unique_ptr<Band>> bands_;
  std::vector<std::unique_ptr<juce::ParameterAttachment>> others_;

  audio::EqualizerSettings settings_;
  float sample_rate_;
  audio::EqualizerCurve curve_;
  juce::Path cheese_;
  audio::Spectrum spectrum_;
  std::array<float, kBands.size()> songs_{};

  std::optional<size_t> over_;
  std::optional<Drag> drag_;  // Nothing between drags.
};

}  // namespace panini

#endif
