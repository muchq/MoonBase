#include "domains/media/apps/fullmoon/editor.h"

#include <algorithm>
#include <iterator>
#include <memory>
#include <utility>

#include "domains/media/apps/fullmoon/patch.h"
#include "domains/media/apps/fullmoon/waves.h"
#include "domains/media/libs/audio/ui/editor.h"
#include "domains/media/libs/audio/ui/space.h"

namespace fullmoon {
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
  const juce::SharedResourcePointer<audio::Moonlight> art_;
};

class Editor final : private HoldsArt, public audio::Editor {
 public:
  Editor(juce::AudioProcessorValueTreeState& state, Presets& presets, const Light& light)
      : audio::Editor({
            .state = state,
            .presets = presets,
            .backdrop = art_->nebula,
            .window_height = 20 * kGrid,
            // In the order of kSources.
            .sources = {{kSources[0].name, art_->lfo, art_->lfo, SourceView::Mark::kCircle, true},
                        {kSources[1].name, art_->second_lfo, art_->second_lfo,
                         SourceView::Mark::kDiamond, true}},
            .routes = audio::ViewsOf<kRoutes>(
                [](const Route& route) { return route.depth == &Depths::cutoff_octaves; }),
        }),
        scene_(CreateScene(state, light, *art_)),
        filter_(*state.getParameter(id::kFilterType), [this](float type) {
          for (const char* id : {id::kCutoff, id::kResonance, id::kDrive, id::kKeyTrack})
            KnobFor(id).SetUnused(juce::roundToInt(type) == 0 ? "Filter off" : "");
        }) {
    AddRow(OperatorCard(0), OperatorCard(1));
    AddRow(OperatorCard(2), OperatorCard(3));
    std::vector<Sketch> algorithms;
    for (const Algorithm& algorithm : kAlgorithms) algorithms.push_back(Joined(algorithm));
    Controls voice;
    voice.push_back(Drop(id::kAlgorithm, 14 * kGrid, std::move(algorithms)));
    voice = Joining(std::move(voice), Knobs({id::kFeedback, id::kTune}));
    voice = Joining(std::move(voice), Knobs({id::kGlide}, kNarrow));
    Controls filter;
    filter.push_back(Drop(id::kFilterType, Dropdown::kWidth,
                          {Words("Off"), Response(FilterType::kLowPass),
                           Response(FilterType::kHighPass), Response(FilterType::kBandPass)}));
    filter.push_back(Drop(id::kFilterSlope, Dropdown::kWidth, {Words("12"), Words("24")}));
    filter = Joining(std::move(filter), Knobs({id::kCutoff, id::kResonance, id::kDrive}));
    filter = Joining(std::move(filter), Knobs({id::kKeyTrack}, kNarrow));
    AddRow(Across(2, Titled("Voice", std::move(voice))),
           Across(2, Titled("Filter", std::move(filter))));
    const auto swings = [&](size_t i) {
      const auto& ids = id::kSwing[i];
      return Moving(kSources[i].index, Swings(ids.shape, ids.sync, ids.rate));
    };
    AddRow(swings(0), swings(1),
           Across(2, Titled("Output", Joining(Knobs({id::kLevel, id::kSpread}),
                                              Knobs({id::kVelocity}, kNarrow)))));
    filter_.sendInitialUpdate();
    Finish(*scene_);
  }

 private:
  static Controls Joining(Controls first, Controls rest) {
    std::ranges::move(rest, std::back_inserter(first));
    return first;
  }

  std::unique_ptr<audio::Section> OperatorCard(size_t i) {
    const auto& ids = id::kOperator[i];
    Controls controls;
    controls.push_back(Drop(ids.wave, Dropdown::kWidth, Shapes()));
    controls = Joining(std::move(controls), Knobs({ids.coarse, ids.fine, ids.level}));
    return Across(
        2, Titled("Op " + juce::String(i + 1),
                  Joining(std::move(controls),
                          Knobs({ids.attack, ids.decay, ids.sustain, ids.release}, kNarrow))));
  }

  const std::unique_ptr<juce::Component> scene_;
  juce::ParameterAttachment filter_;
};

}  // namespace

std::unique_ptr<juce::AudioProcessorEditor> CreateEditor(juce::AudioProcessorValueTreeState& state,
                                                         Presets& presets, const Light& light) {
  return std::make_unique<Editor>(state, presets, light);
}

}  // namespace fullmoon
