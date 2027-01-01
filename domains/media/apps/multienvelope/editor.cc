#include "domains/media/apps/multienvelope/editor.h"

#include <cmath>
#include <functional>
#include <utility>
#include <vector>

#include "domains/media/apps/multienvelope/parameters.h"
#include "domains/media/libs/audio/ui/editor.h"
#include "domains/media/libs/audio/ui/space.h"

namespace multienvelope {
namespace {

using audio::Dropdown;
using audio::kNarrow;
using audio::Sketch;
using audio::Words;
using audio::look::kGrid;

// Here first, for the base below to draw with.
struct HoldsArt {
  const juce::SharedResourcePointer<audio::DaySpace> space_;
};

// An envelope with a moon at its top.
Sketch MoonOnAPeak() {
  return [moon = audio::Phases({{{0.3f, 0.28f}, 0.14f, 0.5f}})](juce::Graphics& g,
                                                                juce::Rectangle<int> area) {
    moon(g, area);
    const auto box = area.toFloat();
    const auto at = [&](float x, float y) { return box.getRelativePoint(x, y); };
    juce::Path shape;
    shape.startNewSubPath(at(0.04f, 0.92f));
    shape.lineTo(at(0.3f, 0.5f));
    shape.quadraticTo(at(0.4f, 0.72f), at(0.58f, 0.72f));
    shape.lineTo(at(0.76f, 0.72f));
    shape.quadraticTo(at(0.82f, 0.9f), at(0.96f, 0.92f));
    g.strokePath(shape, juce::PathStrokeType(2.5f, juce::PathStrokeType::curved,
                                             juce::PathStrokeType::rounded));
  };
}

// A shape between points, in small.
Sketch Drawing(const Shape& shape) {
  return audio::Plot([shape](float along) { return 2.0f * shape.At(along) - 1.0f; });
}
Sketch Adsr() {
  return Drawing(Shape(
      {{0.0f, 0.0f}, {0.2f, 1.0f, -0.5f}, {0.45f, 0.5f}, {0.75f, 0.5f, -0.5f}, {1.0f, 0.0f}}));
}
Sketch Custom() {
  return Drawing(Shape({{0.0f, 0.0f}, {0.25f, 1.0f}, {0.5f, 0.3f}, {0.75f, 0.8f}, {1.0f, 0.0f}}));
}

// An LFO's wave, in small. In the order of kWaves.
std::vector<Sketch> Waves() {
  const auto wiggle = [](float along) {
    return 0.6f * std::sin(17.0f * along) + 0.4f * std::sin(41.0f * along * along);
  };
  return {
      audio::Plot([](float along) { return std::sin(juce::MathConstants<float>::twoPi * along); }),
      audio::Cycles(audio::Wave::kTriangle, 0.5f),
      audio::Cycles(audio::Wave::kPulse, 0.5f),
      audio::Cycles(audio::Wave::kSaw, 0.5f),
      audio::Cycles(audio::Wave::kSaw, 0.5f, true),
      audio::Steps(),
      audio::Swinging(audio::LfoShape::kSmooth),
      audio::Swinging(audio::LfoShape::kPerlin),
      audio::Swinging(audio::LfoShape::kWalk),
      audio::Swinging(audio::LfoShape::kCoin),
      audio::Plot(wiggle),
      Custom()};
}

class Editor final : private HoldsArt, public audio::Editor {
 public:
  Editor(juce::AudioProcessorValueTreeState& state, audio::Presets& presets, Drawn& drawn,
         const Playing& playing, size_t& picked)
      : audio::Editor({
            .state = state,
            .presets = presets,
            .backdrop = space_->nebula,
            .window_height = 42 * kGrid,
            .invitation = "Click a tile to edit it, and drag its shape",
            .sources = {},
            .routes = {},
            .mark = MoonOnAPeak(),
            .poster = audio::MarkPoster(MoonOnAPeak(), space_->nebula.theme().ink,
                                        "Eight spare hands for your knobs."),
        }),
        state_(state),
        picked_(picked),
        scene_(state, drawn, playing, picked, *space_) {
    scene_.on_pick = [this](size_t output) { Edit(output); };
    scene_.on_hint = [this](const juce::String& text) { Hint(text); };
    std::vector<std::unique_ptr<audio::Section>> pages;
    for (size_t i = 0; i < kEnvelopes; ++i) pages.push_back(Card(i, EnvelopeControls(i)));
    for (size_t i = 0; i < kLfos; ++i) pages.push_back(Card(kEnvelopes + i, LfoControls(i)));
    AddPages(std::move(pages));
    Edit(picked_);
    Finish(scene_);
  }

 private:
  void Edit(size_t output) {
    picked_ = output;
    ShowPage(output);
    scene_.repaint();
  }

  void Watch(const char* id, std::function<void(float)> changed) {
    watches_.push_back(
        std::make_unique<juce::ParameterAttachment>(*state_.getParameter(id), std::move(changed)));
    watches_.back()->sendInitialUpdate();
  }

  Controls EnvelopeControls(size_t envelope) {
    const auto& ids = id::kEnvelope[envelope];
    auto controls = Together(
        Drop(ids.shape, Dropdown::kWidth, {Adsr(), Custom()}),
        Knobs({ids.attack, ids.decay, ids.sustain, ids.release}, kNarrow),
        Knobs({ids.attack_bend, ids.decay_bend, ids.release_bend}), Knobs({ids.length}, kNarrow),
        Drop(ids.notes, 11 * kGrid, {Words("Every"), Words("First")}), Knobs({ids.amount}, kNarrow),
        Drop(ids.way, Dropdown::kWidth, {Words("Up"), Words("Down")}), Knobs({ids.cc}, kNarrow));
    Watch(ids.shape, [this, &ids](float shape) {
      const bool custom = shape > 0.5f;
      for (const char* id : {ids.attack, ids.decay, ids.sustain, ids.release, ids.attack_bend,
                             ids.decay_bend, ids.release_bend})
        KnobFor(id).SetUnused(custom ? "Custom" : "");
      KnobFor(ids.length).SetUnused(custom ? "" : "ADSR");
    });
    return controls;
  }

  Controls LfoControls(size_t lfo) {
    const auto& ids = id::kLfo[lfo];
    std::vector<Sketch> lengths, runs;
    for (const auto& length : audio::kNoteLengths) lengths.push_back(Words(length.label));
    for (const char* run : audio::kLfoRuns) runs.push_back(Words(run));
    auto controls =
        Together(Drop(ids.shape, 10 * kGrid, Waves()), Drop(ids.sync, 10 * kGrid, lengths),
                 Knobs({ids.rate}, kNarrow), Drop(ids.run, Dropdown::kWidth, runs),
                 Drop(ids.polarity, 10 * kGrid, {Words("Bipolar"), Words("Unipolar")}),
                 Knobs({ids.amount, ids.cc}, kNarrow));
    Watch(ids.sync, [this, &ids](float length) {
      KnobFor(ids.rate).SetUnused(juce::roundToInt(length) == 0 ? "" : "Synced");
    });
    return controls;
  }

  std::unique_ptr<audio::Section> Card(size_t output, Controls controls) {
    auto card = Titled(NameOf(output), std::move(controls));
    // To the others, for whoever can't click on a tile.
    std::vector<std::unique_ptr<audio::Key>> keys;
    for (size_t to = 0; to < kOutputs; ++to) {
      const auto picture =
          [draw = Words((to < kEnvelopes ? "E" : "L") + juce::String(to % kEnvelopes + 1)),
           here = to == output,
           blue = space_->nebula.theme().blue](juce::Graphics& g, juce::Rectangle<int> area) {
            if (here) g.setColour(blue);
            draw(g, area);
          };
      keys.push_back(std::make_unique<audio::Key>("edit " + NameOf(to), "Edit " + NameOf(to),
                                                  picture, [this, to] { Edit(to); }));
    }
    card->AddKeys(std::move(keys));
    return card;
  }

  juce::AudioProcessorValueTreeState& state_;
  size_t& picked_;
  Scene scene_;
  std::vector<std::unique_ptr<juce::ParameterAttachment>> watches_;
};

}  // namespace

std::unique_ptr<juce::AudioProcessorEditor> CreateEditor(juce::AudioProcessorValueTreeState& state,
                                                         audio::Presets& presets, Drawn& drawn,
                                                         const Playing& playing, size_t& picked) {
  return std::make_unique<Editor>(state, presets, drawn, playing, picked);
}

}  // namespace multienvelope
