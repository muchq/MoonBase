#include "domains/media/apps/moono/editor.h"

#include <memory>
#include <utility>

#include "domains/media/apps/moono/parameters.h"
#include "domains/media/libs/audio/ui/editor.h"
#include "domains/media/libs/audio/ui/space.h"

namespace moono {
namespace {

using audio::Cycles;
using audio::Dropdown;
using audio::Picker;
using audio::Response;
using audio::Slide;
using audio::SourceView;
using audio::Words;
using audio::look::kGrid;

// Here first, for the base below to draw with.
struct HoldsArt {
  const juce::SharedResourcePointer<audio::DaySpace> art_;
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
            .poster = audio::MoonPoster("One voice in all that space.", *art_),
        }),
        scene_(audio::CreateSpaceScene(state, moons, *art_)),
        wave_(*state.getParameter(id::kWave), [this](float wave) { ShowWidthUse(wave); }) {
    auto oscillator = Knobs({id::kTune, id::kWidth});
    oscillator.insert(oscillator.begin(),
                      Drop(id::kWave, 11 * kGrid,
                           {Cycles(Wave::kSaw, 0.7f), Cycles(Wave::kPulse, 0.7f),
                            Cycles(Wave::kTriangle, 0.7f)}));
    for (auto& control : Copies(id::kUnison, id::kDetune)) oscillator.push_back(std::move(control));
    auto sub = Knobs({id::kSubLevel});
    sub.insert(sub.begin(), Pick(id::kSubOctave, Picker::kNumber,
                                 {Words(juce::CharPointer_UTF8("\u22121")),
                                  Words(juce::CharPointer_UTF8("\u22122"))}));
    sub.insert(sub.begin(), Drop(id::kSubShape, 11 * kGrid,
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

    auto envelope = Knobs({id::kAttack, id::kDecay, id::kSustain, id::kRelease});
    envelope.push_back(Pick(id::kRetrigger, Picker::kNumber, {Words("Off"), Words("On")}));

    AddRow(Titled("Oscillator", std::move(oscillator)), Titled("Sub", std::move(sub)),
           Titled("Glide", std::move(glide)), Titled("Noise", Knobs({id::kNoiseLevel})));
    AddRow(Titled("Filter", std::move(filter)),
           Across(2, Moving(kLfo.index, Swings(id::kShape, id::kSync, id::kRate))),
           Titled("Output", Knobs({id::kLevel})));
    AddRow(
        Moving(kEnvelope.index, std::move(envelope)),
        Across(2, Moving(kSecondEnvelope.index, Knobs({id::kSecondAttack, id::kSecondDecay,
                                                       id::kSecondSustain, id::kSecondRelease}))),
        Handles("Play", {kVelocity.index, kWheel.index}));
    AddFx();
    wave_.sendInitialUpdate();
    Finish(*scene_);
  }

 private:
  // Only a pulse has a width.
  void ShowWidthUse(float wave) {
    const bool pulse = static_cast<Wave>(juce::roundToInt(wave)) == Wave::kPulse;
    KnobFor(id::kWidth).SetUnused(pulse ? "" : "Pulse only");
  }

  const std::unique_ptr<juce::Component> scene_;
  juce::ParameterAttachment wave_;
};

}  // namespace

std::unique_ptr<juce::AudioProcessorEditor> CreateEditor(juce::AudioProcessorValueTreeState& state,
                                                         Presets& presets,
                                                         const audio::Moons& moons) {
  return std::make_unique<Editor>(state, presets, moons);
}

}  // namespace moono
