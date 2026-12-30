#include "domains/media/apps/billionaire/editor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <utility>

#include "domains/media/apps/billionaire/envelope_curve.h"
#include "domains/media/apps/billionaire/patch.h"
#include "domains/media/apps/billionaire/poster.h"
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
  return [&algorithm](juce::Graphics& g, juce::Rectangle<int> area) {
    constexpr float kDot = 0.75f * kGrid;
    const auto places = Places(algorithm, area.toFloat(), {2.0f * kGrid, 1.25f * kGrid});
    for (size_t i = 0; i < kOperators; ++i) {
      for (size_t to = 0; to < i; ++to)
        if (algorithm.into[i][to]) g.drawLine({places[i], places[to]}, 1.5f);
      g.fillEllipse(juce::Rectangle<float>(kDot, kDot).withCentre(places[i]));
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
  Editor(juce::AudioProcessorValueTreeState& state, Presets& presets, const Light& light,
         size_t& picked)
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
            .mark = audio::Phases({{{0.5f, 0.5f}, 0.46f, 1.0f}}),
            .poster = AboutPoster(),
        }),
        picked_(picked),
        scene_(CreateScene(state, light, picked, *art_,
                           {.on_pick = [this](size_t i) { Edit(i); },
                            .on_hint = [this](const juce::String& text) { Hint(text); }})),
        filter_(*state.getParameter(id::kFilterType),
                [this, &state](float type) {
                  Spreads(state);
                  for (const char* id : {id::kCutoff, id::kResonance, id::kDrive, id::kKeyTrack})
                    KnobFor(id).SetUnused(juce::roundToInt(type) == 0 ? "Filter off" : "");
                  slope_->SetUnused(juce::roundToInt(type) == 0 ? "Filter off" : "");
                }),
        voice_mode_(*state.getParameter(id::kVoiceMode), [this, &state](float) { Spreads(state); }),
        algorithm_(*state.getParameter(id::kAlgorithm), [this](float choice) {
          const auto& algorithm = kAlgorithms[static_cast<size_t>(juce::roundToInt(choice))];
          clean_sub_->SetUnused(algorithm.has_sub() ? "" : "1 alone");
        }) {
    std::vector<std::unique_ptr<audio::Section>> operators;
    for (size_t i = 0; i < kOperators; ++i) operators.push_back(OperatorCard(state, i));
    AddPages(std::move(operators));
    std::vector<Sketch> algorithms;
    for (const Algorithm& algorithm : kAlgorithms) algorithms.push_back(Joined(algorithm));
    auto clean_sub = Drop(id::kCleanSub, Dropdown::kWidth, {Words("Off"), Words("On")});
    clean_sub_ = clean_sub.get();
    auto slope = Drop(id::kFilterSlope, Dropdown::kWidth, {Words("12"), Words("24")});
    slope_ = slope.get();
    auto type = Drop(id::kFilterType, 10 * kGrid,
                     {Words("Off"), Response(FilterType::kLowPass), Response(FilterType::kHighPass),
                      Response(FilterType::kBandPass), ThreeNotches()});
    AddRow(Titled("Wiring", Together(Drop(id::kAlgorithm, 14 * kGrid, std::move(algorithms)),
                                     Knobs({id::kFeedback}), std::move(clean_sub))),
           Across(2, Titled("Filter", Together(std::move(type), std::move(slope),
                                               Knobs({id::kCutoff, id::kResonance, id::kDrive}),
                                               Knobs({id::kKeyTrack}, kNarrow)))),
           Titled("Distortion", Knobs({id::kDistortion, id::kTone})));
    const auto swings = [&](size_t i) {
      const auto& ids = id::kSwing[i];
      return Moving(kSources[i].index, Swings(ids.shape, ids.sync, ids.rate, ids.run));
    };
    // One at each end, for every separator to line up with the row above.
    AddRow(swings(0),
           Across(2, Titled("Voice", Together(Drop(id::kVoiceMode, 10 * kGrid,
                                                   {Words("Poly"), Words("Mono"), Words("Legato")}),
                                              Knobs({id::kTune}), Knobs({id::kGlide}, kNarrow),
                                              Knobs({id::kLevel, id::kSpread}),
                                              Knobs({id::kVelocity}, kNarrow)))),
           swings(1));
    AddFx(3);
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
    algorithm_.sendInitialUpdate();
    Edit(picked_);
    Finish(*scene_);
  }

 private:
  void Edit(size_t i) {
    picked_ = i;
    ShowPage(i);
    scene_->repaint();
  }

  // A note by itself stays in the middle, and only notches part.
  void Spreads(const juce::AudioProcessorValueTreeState& state) {
    // The parameter itself, as what a PatchReader sees follows it later.
    const auto chosen = [&](const char* id) {
      return dynamic_cast<const juce::AudioParameterChoice&>(*state.getParameter(id)).getIndex();
    };
    const bool alone = chosen(id::kVoiceMode) != static_cast<int>(VoiceMode::kPoly) &&
                       chosen(id::kFilterType) != static_cast<int>(FilterChoice::kNotches);
    KnobFor(id::kSpread).SetUnused(alone ? "Notches only" : "");
  }

  // So that one LFO can be taken to any operator.
  void DraggedOver(juce::Point<int> at) override {
    if (const auto over = scene_->OperatorAt(scene_->getLocalPoint(this, at))) Edit(*over);
  }

  std::unique_ptr<audio::Section> OperatorCard(juce::AudioProcessorValueTreeState& state,
                                               size_t i) {
    const auto& ids = id::kOperator[i];
    auto card =
        Across(4, Titled("Op " + juce::String(i + 1),
                         Together(Drop(ids.wave, Dropdown::kWidth, Shapes()),
                                  Knobs({ids.coarse, ids.fine, ids.level}),
                                  Knobs({ids.attack, ids.decay, ids.sustain, ids.release}, kNarrow),
                                  std::make_unique<EnvelopeCurve>(state, ids, 72 * kGrid,
                                                                  audio::look::kRust.caps[i]))));
    // To the others, for whoever can't click on the scene.
    std::vector<std::unique_ptr<audio::Key>> keys;
    for (size_t to = 0; to < kOperators; ++to) {
      const juce::String number(to + 1);
      const auto picture = [draw = Words(number), here = to == i](juce::Graphics& g,
                                                                  juce::Rectangle<int> area) {
        if (here) g.setColour(audio::look::kRust.blue);
        draw(g, area);
      };
      keys.push_back(std::make_unique<audio::Key>("operator " + number, "Edit operator " + number,
                                                  picture, [this, to] { Edit(to); }));
    }
    card->AddKeys(std::move(keys));
    return card;
  }

  size_t& picked_;
  const std::unique_ptr<Scene> scene_;
  audio::Control* clean_sub_ = nullptr;
  audio::Control* slope_ = nullptr;
  juce::ParameterAttachment filter_, voice_mode_, algorithm_;
  std::vector<std::unique_ptr<juce::ParameterAttachment>> distorts_;
};

}  // namespace

std::unique_ptr<juce::AudioProcessorEditor> CreateEditor(juce::AudioProcessorValueTreeState& state,
                                                         Presets& presets, const Light& light,
                                                         size_t& picked) {
  return std::make_unique<Editor>(state, presets, light, picked);
}

}  // namespace billionaire
