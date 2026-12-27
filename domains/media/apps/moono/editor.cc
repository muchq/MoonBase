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
using audio::Steps;
using audio::Words;
using audio::look::kGrid;

// Here first, for the base below to draw with.
struct HoldsArt {
  const juce::SharedResourcePointer<audio::Space> art_;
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
            .sources = {{kLfo.name, audio::kLfoColour, audio::kLfoColour, SourceView::Mark::kCircle,
                         true},
                        {kEnvelope.name, audio::kEnvelopeColour, audio::kEnvelopeText,
                         SourceView::Mark::kPeak, false}},
            .routes = audio::ViewsOf<kRoutes>(
                [](const Route& route) { return route.depth == &Depths::cutoff_octaves; }),
        }),
        scene_(audio::CreateSpaceScene(state, moons)),
        wave_(*state.getParameter(id::kWave), [this](float wave) { ShowWidthUse(wave); }) {
    auto oscillator = Knobs({id::kTune, id::kWidth});
    oscillator.insert(oscillator.begin(),
                      Drop(id::kWave, 11 * kGrid,
                           {Cycles(Wave::kSaw, 0.7f), Cycles(Wave::kPulse, 0.7f),
                            Cycles(Wave::kTriangle, 0.7f)}));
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

    auto lfo = Knobs({id::kRate});
    lfo.insert(lfo.begin(),
               Drop(id::kShape, 16 * kGrid,
                    {Cycles(Wave::kTriangle, 0.5f), Cycles(Wave::kPulse, 0.5f),
                     Cycles(Wave::kSaw, 0.5f), Cycles(Wave::kSaw, 0.5f, true), Steps()}));

    AddRow(Titled("Oscillator", std::move(oscillator)), Titled("Sub", std::move(sub)),
           Titled("Glide", std::move(glide)), Moving(kLfo.index, std::move(lfo)));
    AddRow(Titled("Filter", std::move(filter)),
           Moving(kEnvelope.index, Knobs({id::kAttack, id::kDecay, id::kSustain, id::kRelease})),
           Titled("Output", Knobs({id::kLevel})));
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
