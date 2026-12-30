#include "domains/media/apps/polymoon/editor.h"

#include <memory>
#include <utility>

#include "domains/media/apps/polymoon/patch.h"
#include "domains/media/libs/audio/ui/editor.h"
#include "domains/media/libs/audio/ui/space.h"

namespace polymoon {
namespace {

using audio::Cycles;
using audio::Dropdown;
using audio::Picker;
using audio::Response;
using audio::SourceView;
using audio::Words;
using audio::look::kGrid;

// Here first, for the base below to draw with.
struct HoldsArt {
  const juce::SharedResourcePointer<audio::NightSpace> art_;
};

class Editor final : private HoldsArt, public audio::Editor {
 public:
  Editor(juce::AudioProcessorValueTreeState& state, Presets& presets, const audio::Moons& moons)
      : audio::Editor({
            .state = state,
            .presets = presets,
            .backdrop = art_->nebula,
            .window_height = 24 * kGrid,
            // In the order of kSources.
            .sources = {{kLfo.name, art_->lfo, art_->lfo_text, SourceView::Mark::kCircle, true},
                        {kEnvelope.name, art_->envelope, art_->envelope_text,
                         SourceView::Mark::kPeak, false},
                        {kSecondEnvelope.name, art_->second_envelope, art_->second_envelope,
                         SourceView::Mark::kDiamond, false},
                        {kVelocity.name, art_->velocity, art_->velocity, SourceView::Mark::kStar,
                         false},
                        {kWheel.name, art_->wheel, art_->wheel, SourceView::Mark::kSquare, false}},
            .routes = audio::ViewsOf<kRoutes>(
                [](const Route& route) { return route.depth == &Depths::cutoff_octaves; }),
            .mark = audio::Phases({{{0.35f, 0.37f}, 0.32f, 0.35f},
                                   {{0.82f, 0.64f}, 0.17f, 0.6f},
                                   {{0.4f, 0.88f}, 0.11f, 1.0f}}),
            .poster = audio::PlanetPoster("Eight moons. Any chord.", *art_),
        }),
        scene_(audio::CreateSpaceScene(state, moons, *art_)),
        wave_(*state.getParameter(id::kWave), [this](float wave) { Show(first_pulse_, wave); }),
        second_wave_(*state.getParameter(id::kSecondWave),
                     [this](float wave) { Show(second_pulse_, wave); }) {
    auto global = Knobs({id::kTune, id::kWidth, id::kGlide});
    for (auto& control : Copies(id::kUnison, id::kDetune)) global.push_back(std::move(control));
    // The sound's path, then what moves it.
    AddRow(Titled("Osc 1", With(Wave3(id::kWave), Knobs({id::kFirstLevel}))),
           Titled("Osc 2", With(Wave3(id::kSecondWave), Knobs({id::kInterval, id::kSecondLevel}))),
           Titled("Noise", Knobs({id::kNoiseLevel})), Titled("Global", std::move(global)));
    AddRow(
        Across(2,
               Titled("Filter",
                      With(Drop(id::kFilterType, Dropdown::kWidth,
                                {Response(FilterType::kLowPass), Response(FilterType::kHighPass),
                                 Response(FilterType::kBandPass), Response(FilterType::kNotch)}),
                           With(Drop(id::kFilterSlope, Dropdown::kWidth,
                                     {Words("12"), Words("24"), Words("48")}),
                                Knobs({id::kCutoff, id::kResonance, id::kKeyTrack, id::kDrive}))))),
        Handles("Play", {kVelocity.index, kWheel.index}),
        Titled("Output", Knobs({id::kLevel, id::kSpread, id::kStereo, id::kVelocity})));
    auto envelope = Knobs({id::kAttack, id::kDecay, id::kSustain, id::kRelease});
    envelope.push_back(Pick(id::kRetrigger, Picker::kNumber, {Words("Off"), Words("On")}));
    AddRow(Moving(kLfo.index, Swings(id::kShape, id::kSync, id::kRate)),
           Across(2, Moving(kEnvelope.index, std::move(envelope))),
           Moving(kSecondEnvelope.index, Knobs({id::kSecondAttack, id::kSecondDecay,
                                                id::kSecondSustain, id::kSecondRelease})));
    AddFx();
    wave_.sendInitialUpdate();
    second_wave_.sendInitialUpdate();
    Finish(*scene_);
  }

 private:
  std::unique_ptr<audio::Control> Wave3(const char* id) {
    return Drop(
        id, 11 * kGrid,
        {Cycles(Wave::kSaw, 0.7f), Cycles(Wave::kPulse, 0.7f), Cycles(Wave::kTriangle, 0.7f)});
  }
  static Controls With(std::unique_ptr<audio::Control> first, Controls rest) {
    rest.insert(rest.begin(), std::move(first));
    return rest;
  }

  // Only a pulse has a width, and either oscillator can be one.
  void Show(bool& pulse, float wave) {
    pulse = static_cast<Wave>(juce::roundToInt(wave)) == Wave::kPulse;
    KnobFor(id::kWidth).SetUnused(first_pulse_ || second_pulse_ ? "" : "Pulse only");
  }

  const std::unique_ptr<juce::Component> scene_;
  bool first_pulse_ = false;
  bool second_pulse_ = false;
  juce::ParameterAttachment wave_;
  juce::ParameterAttachment second_wave_;
};

}  // namespace

std::unique_ptr<juce::AudioProcessorEditor> CreateEditor(juce::AudioProcessorValueTreeState& state,
                                                         Presets& presets,
                                                         const audio::Moons& moons) {
  return std::make_unique<Editor>(state, presets, moons);
}

}  // namespace polymoon
