#include "domains/media/apps/moono/editor.h"

#include <cmath>
#include <memory>
#include <utility>

#include "domains/media/apps/moono/art.h"
#include "domains/media/apps/moono/parameters.h"
#include "domains/media/libs/audio/dsp/filter.h"
#include "domains/media/libs/audio/ui/editor.h"

namespace moono {
namespace {

using audio::Cycles;
using audio::Dropdown;
using audio::Picker;
using audio::Response;
using audio::Slide;
using audio::SourceView;
using audio::Steps;
using audio::Words;
using audio::look::kGrid;

// The sky. The mist along the bottom is the filter's response from 20 Hz to
// 20 kHz, and the fainter bank behind it sketches one note's envelope. The
// planet stands at the cutoff, higher with more resonance, and dragging it sets
// both. Its moon goes round once for each cycle of the LFO.
class Scene final : public juce::Component, private juce::Timer {
 public:
  Scene(juce::AudioProcessorValueTreeState& state, const std::atomic<float>& lfo_phase)
      : patch_(state),
        lfo_phase_(lfo_phase),
        cutoff_(*state.getParameter(id::kCutoff), [this](float) { repaint(); }),
        resonance_(*state.getParameter(id::kResonance), [this](float) { repaint(); }) {
    setComponentID("scene");
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
    startTimerHz(30);
  }

  bool hitTest(int x, int y) override {
    return Planet().getDistanceFrom(juce::Point<int>(x, y).toFloat()) <= kPlanet;
  }

  void mouseDown(const juce::MouseEvent& event) override {
    grip_ = Planet() - event.position;
    cutoff_.beginGesture();
    resonance_.beginGesture();
  }

  void mouseDrag(const juce::MouseEvent& event) override {
    const auto planet = event.position + grip_;
    const float along = juce::jlimit(0.0f, 1.0f, planet.x / static_cast<float>(getWidth()));
    const float down = planet.y / static_cast<float>(getHeight());
    cutoff_.setValueAsPartOfGesture(kLowHz * std::pow(kHighHz / kLowHz, along));
    resonance_.setValueAsPartOfGesture(
        juce::jlimit(0.0f, 1.0f, (kPlanetLow - down) / kPlanetClimb));
  }

  void mouseUp(const juce::MouseEvent&) override {
    cutoff_.endGesture();
    resonance_.endGesture();
  }

  void mouseDoubleClick(const juce::MouseEvent&) override {
    const Patch initial;
    cutoff_.setValueAsCompleteGesture(initial.cutoff_hz);
    resonance_.setValueAsCompleteGesture(initial.resonance);
  }

  void paint(juce::Graphics& g) override {
    drawn_ = patch_.Read();
    g.setColour(kVeil);
    g.fillPath(EnvelopeBank());
    {
      const juce::Graphics::ScopedSaveState saved(g);
      g.addTransform(AroundPlanet());
      const float angle = juce::MathConstants<float>::twoPi * lfo_phase_;
      const juce::Point<float> moon(kOrbitWidth * std::cos(angle), kOrbitHeight * std::sin(angle));
      const bool in_front = moon.y >= 0.0f;
      if (!in_front) DrawMoon(g, moon);
      g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
      g.setOpacity(1.0f);  // Not the last colour's.
      g.drawImage(art_->planet,
                  juce::Rectangle<float>(4.5f * kPlanet, 2.25f * kPlanet).withCentre({}));
      if (in_front) DrawMoon(g, moon);
    }
    g.setColour(kMist);
    g.fillPath(FilterMist());
    audio::look::Place(g, art_->nebula.Glass(), getLocalBounds());
  }

 private:
  static constexpr float kLowHz = 20.0f;
  static constexpr float kHighHz = 20000.0f;
  static constexpr float kPlanet = 3.0f * kGrid;  // Its radius, without the rings.
  // Where the planet stands without resonance, and how far full resonance lifts
  // it, as parts of the height.
  static constexpr float kPlanetLow = 0.4f;
  static constexpr float kPlanetClimb = 0.2f;
  static constexpr float kMoon = 0.16f * kPlanet;  // Its radius.
  // Half the moon's orbit, which lies along the rings, as in TippyCasts.
  static constexpr float kOrbitWidth = 2.65f * kPlanet;
  static constexpr float kOrbitHeight = 0.29f * kOrbitWidth;

  void timerCallback() override {
    const Patch patch = patch_.Read();
    const float phase = lfo_phase_;
    if (patch != seen_) {
      repaint();
    } else if (phase != seen_phase_) {
      repaint(Orbit());
    }
    seen_ = patch;
    seen_phase_ = phase;
  }

  // From the planet's centre and the plane of its rings.
  juce::AffineTransform AroundPlanet() const {
    return juce::AffineTransform::rotation(juce::degreesToRadians(-24.0f)).translated(Planet());
  }

  // All the moon can cover: a box round its orbit, whose corners leave room for
  // the moon itself.
  juce::Rectangle<int> Orbit() const {
    return juce::Rectangle<float>(2.0f * kOrbitWidth, 2.0f * kOrbitHeight)
        .withCentre({})
        .transformedBy(AroundPlanet())
        .getSmallestIntegerContainer();
  }

  static void DrawMoon(juce::Graphics& g, juce::Point<float> centre) {
    const auto light = centre + juce::Point<float>(-0.65f, -0.36f) * kMoon;
    juce::ColourGradient shade(juce::Colours::white, light, kLfoColour,
                               light.translated(1.45f * kMoon, 0.0f), true);
    shade.addColour(0.35, juce::Colours::cyan);
    g.setGradientFill(shade);
    g.fillEllipse(juce::Rectangle<float>(2.0f * kMoon, 2.0f * kMoon).withCentre(centre));
  }

  juce::Point<float> Planet() const {
    const Patch patch = patch_.Read();
    return {static_cast<float>(getWidth()) * std::log(patch.cutoff_hz / kLowHz) /
                std::log(kHighHz / kLowHz),
            static_cast<float>(getHeight()) * (kPlanetLow - kPlanetClimb * patch.resonance)};
  }

  // Closes an outline, given as heights from 0 to 1, down to the ground.
  template <typename Height>
  juce::Path Bank(Height height) const {
    const auto width = static_cast<float>(getWidth());
    const auto ground = static_cast<float>(getHeight());
    juce::Path path;
    path.startNewSubPath(0.0f, ground);
    for (float x = 0.0f; x <= width; x += 2.0f) path.lineTo(x, ground * (1.0f - height(x / width)));
    path.lineTo(width, ground);
    path.closeSubPath();
    return path;
  }

  juce::Path FilterMist() const {
    return Bank([this](float x) {
      const float hz = kLowHz * std::pow(kHighHz / kLowHz, x);
      const float db = juce::Decibels::gainToDecibels(
          audio::Filter::Magnitude(
              hz, {drawn_.filter_type, drawn_.filter_slope, drawn_.cutoff_hz, drawn_.resonance}),
          -60.0f);
      return juce::jmap(juce::jlimit(-36.0f, 20.0f, db), -36.0f, 20.0f, 0.02f, 0.5f);
    });
  }

  juce::Path EnvelopeBank() const {
    // Square roots let a 5 ms attack and a 5 s release share the picture.
    const float attack = std::sqrt(drawn_.attack_s) + 0.1f;
    const float decay = std::sqrt(drawn_.decay_s) + 0.1f;
    const float release = std::sqrt(drawn_.release_s) + 0.1f;
    constexpr float kHold = 0.8f;
    const float total = attack + decay + kHold + release;
    return Bank([=, this](float x) {
      const auto ease = [](float t) { return t * t * (3.0f - 2.0f * t); };
      float t = x * total;
      float level = 0.0f;
      if (t < attack) {
        level = ease(t / attack);
      } else if ((t -= attack) < decay) {
        level = juce::jmap(ease(t / decay), 1.0f, drawn_.sustain);
      } else if ((t -= decay) < kHold) {
        level = drawn_.sustain;
      } else if ((t -= kHold) < release) {
        level = drawn_.sustain * (1.0f - ease(t / release));
      }
      return 0.12f + 0.42f * level;
    });
  }

  const PatchReader patch_;
  const std::atomic<float>& lfo_phase_;
  juce::ParameterAttachment cutoff_;
  juce::ParameterAttachment resonance_;
  juce::Point<float> grip_;  // From where the mouse holds the planet to its centre.
  Patch drawn_;
  // What the timer last saw. Painting can't keep this: it may cover only a part.
  Patch seen_ = patch_.Read();
  float seen_phase_ = lfo_phase_;
  const juce::SharedResourcePointer<Art> art_;
};

// Here first, for the base below to draw with.
struct HoldsArt {
  const juce::SharedResourcePointer<Art> art_;
};

class Editor final : private HoldsArt, public audio::Editor {
 public:
  Editor(juce::AudioProcessorValueTreeState& state, Presets& presets,
         const std::atomic<float>& lfo_phase)
      : audio::Editor({
            .state = state,
            .presets = presets,
            .backdrop = art_->nebula,
            .window_height = 24 * kGrid,
            // In the order of kSources.
            .sources = {{kLfo.name, kLfoColour, kLfoColour, SourceView::Mark::kCircle, true},
                        {kEnvelope.name, kEnvelopeColour, kEnvelopeText, SourceView::Mark::kPeak,
                         false}},
            .routes = audio::ViewsOf<kRoutes>(
                [](const Route& route) { return route.depth == &Depths::cutoff_octaves; }),
        }),
        scene_(state, lfo_phase),
        wave_(*state.getParameter(id::kWave), [this](float wave) { ShowWidthUse(wave); }) {
    auto oscillator = Knobs({id::kTune, id::kWidth});
    oscillator.insert(oscillator.begin(),
                      Pick(id::kWave, Picker::kSketch,
                           {Cycles(Wave::kSaw, 0.7f), Cycles(Wave::kPulse, 0.7f),
                            Cycles(Wave::kTriangle, 0.7f)}));
    auto sub = Knobs({id::kSubLevel});
    sub.insert(sub.begin(), Pick(id::kSubOctave, Picker::kNumber,
                                 {Words(juce::CharPointer_UTF8("\u22121")),
                                  Words(juce::CharPointer_UTF8("\u22122"))}));
    sub.insert(sub.begin(), Drop(id::kSubShape, Dropdown::kWidth,
                                 {Cycles(Wave::kPulse, 0.5f), Cycles(Wave::kTriangle, 0.5f),
                                  Cycles(Wave::kSine, 0.5f)}));
    auto glide = Knobs({id::kGlide});
    glide.push_back(Pick(id::kGlideMode, Picker::kWide, {Slide(true), Slide(false)}));
    auto filter = Knobs({id::kCutoff, id::kResonance, id::kKeyTrack, id::kDrive});
    filter.insert(filter.begin(), Drop(id::kFilterSlope, Dropdown::kWidth,
                                       {Words("12"), Words("24"), Words("48")}));
    filter.insert(filter.begin(),
                  Drop(id::kFilterType, Dropdown::kWidth,
                       {Response(FilterType::kLowPass), Response(FilterType::kHighPass),
                        Response(FilterType::kBandPass), Response(FilterType::kNotch)}));

    auto lfo = Knobs({id::kRate});
    lfo.insert(lfo.begin(),
               Drop(id::kShape, 14 * kGrid,
                    {Cycles(Wave::kTriangle, 0.5f), Cycles(Wave::kPulse, 0.5f),
                     Cycles(Wave::kSaw, 0.5f), Cycles(Wave::kSaw, 0.5f, true), Steps()}));

    // What is played, then what shapes it.
    AddRow(Titled("Oscillator", std::move(oscillator)), Titled("Sub", std::move(sub)),
           Titled("Glide", std::move(glide)), Moving(kLfo.index, std::move(lfo)));
    AddRow(Titled("Filter", std::move(filter)),
           Moving(kEnvelope.index, Knobs({id::kAttack, id::kDecay, id::kSustain, id::kRelease})),
           Titled("Output", Knobs({id::kLevel})));
    wave_.sendInitialUpdate();
    Finish(scene_);
  }

 private:
  // Only a pulse has a width.
  void ShowWidthUse(float wave) {
    const bool pulse = static_cast<Wave>(juce::roundToInt(wave)) == Wave::kPulse;
    KnobFor(id::kWidth).SetUnused(pulse ? "" : "Pulse only");
  }

  Scene scene_;
  juce::ParameterAttachment wave_;
};

}  // namespace

std::unique_ptr<juce::AudioProcessorEditor> CreateEditor(juce::AudioProcessorValueTreeState& state,
                                                         Presets& presets,
                                                         const std::atomic<float>& lfo_phase) {
  return std::make_unique<Editor>(state, presets, lfo_phase);
}

}  // namespace moono
