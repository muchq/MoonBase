#include "domains/media/apps/fullmoon/editor.h"

#include <algorithm>
#include <iterator>
#include <memory>
#include <utility>

#include "domains/media/apps/fullmoon/patch.h"
#include "domains/media/libs/audio/ui/editor.h"
#include "domains/media/libs/audio/ui/space.h"

namespace fullmoon {
namespace {

using audio::kNarrow;
using audio::Sketch;
using audio::SourceView;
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
            .window_height = 24 * kGrid,
            // In the order of kSources.
            .sources = {{kSources[0].name, art_->lfo, art_->lfo, SourceView::Mark::kCircle, true}},
            .routes = audio::ViewsOf<kRoutes>([](const Route&) { return false; }),
        }),
        scene_(CreateScene(state, light, *art_)) {
    AddRow(OperatorCard(0), OperatorCard(1));
    AddRow(OperatorCard(2), OperatorCard(3));
    std::vector<Sketch> algorithms;
    for (const Algorithm& algorithm : kAlgorithms) algorithms.push_back(Joined(algorithm));
    Controls voice;
    voice.push_back(Drop(id::kAlgorithm, 14 * kGrid, std::move(algorithms)));
    voice = Joining(std::move(voice), Knobs({id::kFeedback, id::kTune}));
    voice = Joining(std::move(voice), Knobs({id::kGlide, id::kVelocity}, kNarrow));
    AddRow(Across(2, Titled("Voice", std::move(voice))),
           Moving(kSources[0].index, Swings(id::kShape, id::kSync, id::kRate)),
           Titled("Output", Knobs({id::kLevel, id::kSpread})));
    Finish(*scene_);
  }

 private:
  static Controls Joining(Controls first, Controls rest) {
    std::ranges::move(rest, std::back_inserter(first));
    return first;
  }

  std::unique_ptr<audio::Section> OperatorCard(size_t i) {
    const auto& ids = id::kOperator[i];
    auto controls = Joining(Knobs({ids.coarse, ids.fine}, kNarrow), Knobs({ids.level}));
    return Across(
        2, Titled("Op " + juce::String(i + 1),
                  Joining(std::move(controls),
                          Knobs({ids.attack, ids.decay, ids.sustain, ids.release}, kNarrow))));
  }

  const std::unique_ptr<juce::Component> scene_;
};

}  // namespace

std::unique_ptr<juce::AudioProcessorEditor> CreateEditor(juce::AudioProcessorValueTreeState& state,
                                                         Presets& presets, const Light& light) {
  return std::make_unique<Editor>(state, presets, light);
}

}  // namespace fullmoon
