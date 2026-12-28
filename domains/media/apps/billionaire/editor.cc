#include "domains/media/apps/billionaire/editor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <memory>
#include <utility>

#include "domains/media/apps/billionaire/envelope_curve.h"
#include "domains/media/apps/billionaire/patch.h"
#include "domains/media/apps/billionaire/waves.h"
#include "domains/media/libs/audio/dsp/notches.h"
#include "domains/media/libs/audio/ui/editor.h"

namespace billionaire {
namespace {

using audio::Dropdown;
using audio::FilterType;
using audio::kNarrow;
using audio::Response;
using audio::Sketch;
using audio::SourceView;
using audio::Words;
using audio::look::kGrid;

// The scene's picture of an algorithm, in small.
Sketch Joined(const Algorithm& algorithm) {
  return [places = Chart(algorithm), &algorithm](juce::Graphics& g, juce::Rectangle<int> area) {
    constexpr float kAcross = 2.0f * kGrid, kDown = 1.25f * kGrid, kDot = 0.75f * kGrid;
    float left = 0.0f;
    for (const auto& place : places) left = std::min(left, place.x);
    const auto at = [&](size_t i) {
      return area.toFloat().getCentre() +
             juce::Point<float>((places[i].x - left / 2.0f) * kAcross, places[i].y * kDown);
    };
    for (size_t i = 0; i < kOperators; ++i) {
      for (size_t to = 0; to < i; ++to)
        if (algorithm.into[i][to]) g.drawLine({at(i), at(to)}, 1.5f);
      g.fillEllipse(juce::Rectangle<float>(kDot, kDot).withCentre(at(i)));
    }
  };
}

Sketch ThreeNotches() {
  return audio::Plot([](float along) {
    const audio::NotchesSettings settings{.cutoff_hz = 1.0f, .resonance = 0.6f};
    return 2.0f * audio::Notches::Magnitude(std::exp2(-1.5f + 6.0f * along), settings) - 1.0f;
  });
}

// What turns the distortion up from nothing.
constexpr std::array kDistorts{id::kDistortion, "lfo_distortion", "lfo_2_distortion"};

// Two cycles of each wave.
std::vector<Sketch> Shapes() {
  std::vector<Sketch> sketches;
  for (size_t w = 0; w < kWaves.size(); ++w)
    sketches.push_back(
        audio::Plot([part = Waves::Get().With(static_cast<Wave>(w), Waves::kMost)](float along) {
          return part.At(2.0 * static_cast<double>(along));
        }));
  return sketches;
}

// Here first, for the base below to draw with.
struct HoldsArt {
  const juce::SharedResourcePointer<Art> art_;
};

class Editor final : private HoldsArt, public audio::Editor {
 public:
  Editor(juce::AudioProcessorValueTreeState& state, Presets& presets, const Light& light)
      : audio::Editor({
            .state = state,
            .presets = presets,
            .backdrop = art_->panel,
            .window_height = 30 * kGrid,
            .invitation = "Click an operator to edit it. ",
            // In the order of kSources.
            .sources = {{kSources[0].name, art_->lfo, art_->lfo_text, SourceView::Mark::kCircle,
                         true},
                        {kSources[1].name, art_->second_lfo, art_->second_lfo,
                         SourceView::Mark::kDiamond, true}},
            .routes = audio::ViewsOf<kRoutes>([](const Route& route) {
              return route.depth == &Depths::cutoff_octaves || route.depth == &Depths::tone_octaves;
            }),
        }),
        scene_(CreateScene(state, light, *art_,
                           {.on_pick = [this](size_t i) { ShowPage(i); },
                            .on_hint = [this](const juce::String& text) { Hint(text); }})),
        filter_(*state.getParameter(id::kFilterType), [this](float type) {
          for (const char* id : {id::kCutoff, id::kResonance, id::kDrive, id::kKeyTrack})
            KnobFor(id).SetUnused(juce::roundToInt(type) == 0 ? "Filter off" : "");
        }) {
    std::vector<std::unique_ptr<audio::Section>> operators;
    for (size_t i = 0; i < kOperators; ++i) operators.push_back(OperatorCard(state, i));
    AddPages(std::move(operators));
    std::vector<Sketch> algorithms;
    for (const Algorithm& algorithm : kAlgorithms) algorithms.push_back(Joined(algorithm));
    Controls wiring;
    wiring.push_back(Drop(id::kAlgorithm, 14 * kGrid, std::move(algorithms)));
    wiring = Joining(std::move(wiring), Knobs({id::kFeedback}));
    wiring.push_back(Drop(id::kCleanSub, Dropdown::kWidth, {Words("Off"), Words("On")}));
    Controls filter;
    filter.push_back(
        Drop(id::kFilterType, Dropdown::kWidth,
             {Words("Off"), Response(FilterType::kLowPass), Response(FilterType::kHighPass),
              Response(FilterType::kBandPass), ThreeNotches()}));
    filter.push_back(Drop(id::kFilterSlope, Dropdown::kWidth, {Words("12"), Words("24")}));
    filter = Joining(std::move(filter), Knobs({id::kCutoff, id::kResonance, id::kDrive}));
    filter = Joining(std::move(filter), Knobs({id::kKeyTrack}, kNarrow));
    AddRow(Titled("Wiring", std::move(wiring)),
           Titled("Distortion", Knobs({id::kDistortion, id::kTone})),
           Across(2, Titled("Filter", std::move(filter))));
    const auto swings = [&](size_t i) {
      const auto& ids = id::kSwing[i];
      return Moving(kSources[i].index, Swings(ids.shape, ids.sync, ids.rate, ids.run));
    };
    Controls voice = Knobs({id::kTune});
    voice = Joining(std::move(voice), Knobs({id::kGlide}, kNarrow));
    voice = Joining(std::move(voice), Knobs({id::kLevel, id::kSpread}));
    voice = Joining(std::move(voice), Knobs({id::kVelocity}, kNarrow));
    AddRow(swings(0), swings(1), Across(2, Titled("Voice", std::move(voice))));
    for (const char* id : kDistorts)
      distorts_.push_back(std::make_unique<juce::ParameterAttachment>(
          *state.getParameter(id), [this, &state](float) {
            const bool off = std::ranges::all_of(kDistorts, [&](const char* each) {
              const auto& parameter = *state.getParameter(each);
              return parameter.convertFrom0to1(parameter.getValue()) == 0.0f;
            });
            KnobFor(id::kTone).SetUnused(off ? "No drive" : "");
          }));
    distorts_.front()->sendInitialUpdate();
    filter_.sendInitialUpdate();
    Finish(*scene_);
  }

 private:
  static Controls Joining(Controls first, Controls rest) {
    std::ranges::move(rest, std::back_inserter(first));
    return first;
  }

  std::unique_ptr<audio::Section> OperatorCard(juce::AudioProcessorValueTreeState& state,
                                               size_t i) {
    const auto& ids = id::kOperator[i];
    Controls controls;
    controls.push_back(Drop(ids.wave, Dropdown::kWidth, Shapes()));
    controls = Joining(std::move(controls), Knobs({ids.coarse, ids.fine, ids.level}));
    controls = Joining(std::move(controls),
                       Knobs({ids.attack, ids.decay, ids.sustain, ids.release}, kNarrow));
    controls.push_back(
        std::make_unique<EnvelopeCurve>(state, ids, 72 * kGrid, audio::look::kRust.planets[i]));
    return Across(4, Titled("Op " + juce::String(i + 1), std::move(controls)));
  }

  const std::unique_ptr<juce::Component> scene_;
  juce::ParameterAttachment filter_;
  std::vector<std::unique_ptr<juce::ParameterAttachment>> distorts_;
};

}  // namespace

std::unique_ptr<juce::AudioProcessorEditor> CreateEditor(juce::AudioProcessorValueTreeState& state,
                                                         Presets& presets, const Light& light) {
  return std::make_unique<Editor>(state, presets, light);
}

}  // namespace billionaire
