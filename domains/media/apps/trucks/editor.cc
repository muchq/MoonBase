#include "domains/media/apps/trucks/editor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <utility>
#include <vector>

#include "domains/media/apps/trucks/patch.h"
#include "domains/media/apps/trucks/poster.h"
#include "domains/media/apps/trucks/shell.h"
#include "domains/media/libs/audio/ui/editor.h"

namespace trucks {
namespace {

using audio::Dropdown;
using audio::FilterType;
using audio::kNarrow;
using audio::Response;
using audio::Sketch;
using audio::SourceView;
using audio::Words;
using audio::look::kGrid;
using audio::look::Theme;

// Dusk at the skatepark. The knobs are wheels.
const Theme kDusk = [] {
  Theme theme = audio::look::kNight;
  theme.caps = {juce::Colour(0xff2fd6c3), juce::Colour(0xffffc53a), juce::Colour(0xffff5a4e),
                juce::Colour(0xffff8f3a), juce::Colour(0xff9be84a), juce::Colour(0xffd6d3ea)};
  theme.glow = juce::Colour(0xffd0557a);
  return theme;
}();

// What every open editor shares.
struct Art {
  Paints paints{.layers = {kDusk.caps[kNoise], kDusk.caps[kMetal], kDusk.caps[kBoom]},
                .envelope = juce::Colour(0xffff8fd0),
                .line = juce::Colour(0xfffff3e0)};
  juce::Colour lfo{0xff8fc7ff};
  juce::Colour velocity{0xffd9f27a};
  audio::look::Backdrop backdrop{kDusk, [] {
                                   juce::Image sky(juce::Image::RGB, 90, 160, true);
                                   juce::Graphics g(sky);
                                   juce::ColourGradient light(juce::Colour(0xff120a34), 90.0f, 0.0f,
                                                              juce::Colour(0xff1a1038), 0.0f, 0.0f,
                                                              false);
                                   light.addColour(0.14, juce::Colour(0xff3b1d68));
                                   light.addColour(0.26, juce::Colour(0xff8a3474));
                                   // The sun has just gone behind the floor of the park.
                                   light.addColour(0.32, juce::Colour(0xffd9705f));
                                   light.addColour(0.33, juce::Colour(0xff1d1236));
                                   g.setGradientFill(light);
                                   g.fillAll();
                                   return sky;
                                 }};
};
// Here first, for the base below to draw with.
struct HoldsArt {
  const juce::SharedResourcePointer<Art> art_;
};

// A layer's sound, in small.
Sketch PictureOf(size_t layer) {
  constexpr std::array kHiss{0.0f, 0.7f, -0.5f, 0.3f, -1.0f, 1.0f, -0.2f, 0.6f, -0.7f, 0.0f};
  if (layer == kNoise)
    return audio::Plot([=](float along) {
      const float at = along * static_cast<float>(kHiss.size() - 1);
      const auto before = std::min(static_cast<size_t>(at), kHiss.size() - 2);
      return std::lerp(kHiss[before], kHiss[before + 1], at - static_cast<float>(before));
    });
  const auto wave = [](float cycles) {
    return std::sin(juce::MathConstants<float>::twoPi * cycles);
  };
  if (layer == kMetal)
    return audio::Plot([=](float along) {
      return (wave(2.0f * along) > 0.0f ? 0.6f : -0.6f) +
             (wave(5.4f * along) > 0.0f ? 0.4f : -0.4f);
    });
  // Falling, as one does.
  return audio::Plot([=](float along) { return wave(3.0f * std::sqrt(along)); });
}

// The pitches it rings at, from the lowest.
Sketch Spectrum(Material material) {
  return [material](juce::Graphics& g, juce::Rectangle<int> area) {
    const auto box = area.toFloat().withSizeKeepingCentre(4.0f * kGrid, 2.0f * kGrid);
    for (float ratio : Modes(material)) {
      const float along = std::log(ratio) / std::log(20.0f);
      g.fillRect(juce::Rectangle<float>(2.0f, box.getHeight() / std::sqrt(ratio))
                     .withBottomY(box.getBottom())
                     .withX(box.getX() + along * box.getWidth()));
    }
  };
}

Sketch BoardOnMoons() {
  return [wheels = audio::Phases({{{0.27f, 0.74f}, 0.15f, 0.35f}, {{0.73f, 0.74f}, 0.15f, 0.35f}})](
             juce::Graphics& g, juce::Rectangle<int> area) {
    wheels(g, area);
    const auto box = area.toFloat();
    const auto at = [&](float x, float y) { return box.getRelativePoint(x, y); };
    juce::Path deck;
    deck.startNewSubPath(at(0.06f, 0.24f));
    deck.quadraticTo(at(0.14f, 0.42f), at(0.27f, 0.42f));
    deck.lineTo(at(0.73f, 0.42f));
    deck.quadraticTo(at(0.86f, 0.42f), at(0.94f, 0.24f));
    g.strokePath(deck, juce::PathStrokeType(2.5f, juce::PathStrokeType::curved,
                                            juce::PathStrokeType::rounded));
  };
}

// What turns the shell up from nothing.
constexpr std::array kMixes{id::kShellMix, "env_shell_mix", "lfo_shell_mix", "velocity_shell_mix"};

class Editor final : private HoldsArt, public audio::Editor {
 public:
  Editor(juce::AudioProcessorValueTreeState& state, audio::Presets& presets, const Played& played,
         size_t& picked)
      : audio::Editor({
            .state = state,
            .presets = presets,
            .backdrop = art_->backdrop,
            .window_height = 28 * kGrid,
            .invitation = "Click a ramp to shape it. ",
            // In the order of kSources.
            .sources = {{kSources[0].name, art_->paints.envelope, art_->paints.envelope,
                         SourceView::Mark::kPeak, false},
                        {kSources[1].name, art_->lfo, art_->lfo, SourceView::Mark::kCircle, true},
                        {kSources[2].name, art_->velocity, art_->velocity,
                         SourceView::Mark::kDiamond, false}},
            .routes = audio::ViewsOf<kRoutes>([](const Route& route) {
              for (const auto depth :
                   {&Depths::grain_octaves, &Depths::noise_cutoff_octaves,
                    &Depths::metal_cutoff_octaves, &Depths::boom_octaves, &Depths::shell_octaves,
                    &Depths::ring_octaves, &Depths::noise_decay_octaves,
                    &Depths::metal_decay_octaves, &Depths::boom_decay_octaves})
                if (route.depth == depth) return true;
              return false;
            }),
            .mark = BoardOnMoons(),
            .poster = AboutPoster(),
        }),
        state_(state),
        picked_(picked),
        ramps_(state, played, picked, art_->paints, art_->backdrop) {
    ramps_.on_pick = [this](size_t layer) { Edit(layer); };
    ramps_.on_hint = [this](const juce::String& text) { Hint(text); };

    std::vector<std::unique_ptr<audio::Section>> layers;
    layers.push_back(Card(kNoise, Together(Knobs({id::kGrain, id::kColour}), Filter(kNoise))));
    layers.push_back(Card(kMetal, Together(Drop(id::kMetal, Dropdown::kWidth,
                                                {Words(kMetals[0]), Words(kMetals[1]),
                                                 Words("Bell"), Words(kMetals[3])}),
                                           Knobs({id::kMetalPitch}), Filter(kMetal))));
    layers.push_back(Card(kBoom, Together(Knobs({id::kBoomPitch}), Knobs({id::kDrop}),
                                          Knobs({id::kDropTime}, kNarrow))));
    AddPages(std::move(layers));

    std::vector<Sketch> materials;
    for (size_t i = 0; i < kMaterials.size(); ++i)
      materials.push_back(Spectrum(static_cast<Material>(i)));
    AddRow(
        Titled("Shell", Together(Drop(id::kMaterial, Dropdown::kWidth, std::move(materials)),
                                 Knobs({id::kShellPitch, id::kRing, id::kShellMix}))),
        Titled("Output", Knobs({id::kDrive, id::kWidth, id::kLevel})),
        Titled("Play", Together(Knobs({id::kTune}), Knobs({id::kKeyTrack}, kNarrow),
                                Drop(id::kChoke, Dropdown::kWidth, {Words("Off"), Words("On")}))));
    AddRow(Moving(kSources[0].index, Stages(id::kSpare)),
           Moving(kSources[1].index, Swings(id::kShape, id::kSync, id::kRate, id::kRun)),
           Moving(kSources[2].index, Knobs({id::kVelocity})));

    for (const char* id : kMixes)
      Watch(id, [this](float) {
        const bool off = std::ranges::all_of(kMixes, [&](const char* each) {
          const auto& parameter = *state_.getParameter(each);
          return parameter.convertFrom0to1(parameter.getValue()) == 0.0f;
        });
        for (const char* knob : {id::kShellPitch, id::kRing})
          KnobFor(knob).SetUnused(off ? "No mix" : "");
      });
    Edit(picked_);
    Finish(ramps_);
  }

 private:
  void Edit(size_t layer) {
    picked_ = layer;
    ShowPage(layer);
    ramps_.repaint();
  }

  // So that a source can be taken to any layer.
  void DraggedOver(juce::Point<int> at) override {
    if (const auto* const under = getComponentAt(at))
      for (size_t i = 0; i < kLayers; ++i)
        if (under->getComponentID() == juce::String("layer ") + kLayerNames[i]) return Edit(i);
    const auto there = ramps_.getLocalPoint(this, at);
    if (!ramps_.getLocalBounds().contains(there)) return;
    if (const auto over = ramps_.LayerAt(there)) Edit(*over);
  }

  void Watch(const char* id, std::function<void(float)> changed) {
    watches_.push_back(
        std::make_unique<juce::ParameterAttachment>(*state_.getParameter(id), std::move(changed)));
    watches_.back()->sendInitialUpdate();
  }

  Controls Filter(size_t layer) {
    const auto& ids = id::kFilter[layer];
    return Together(Drop(ids.type, Dropdown::kWidth,
                         {Response(FilterType::kLowPass), Response(FilterType::kHighPass),
                          Response(FilterType::kBandPass), Response(FilterType::kNotch)}),
                    Drop(ids.slope, Dropdown::kWidth, {Words("12"), Words("24"), Words("48")}),
                    Knobs({ids.cutoff, ids.resonance}));
  }

  Controls Stages(const id::Contour& ids) {
    // Nothing moves the spare one's.
    auto knobs = Together(Knobs({ids.attack, ids.hold}, kNarrow),
                          &ids == &id::kSpare ? Knobs({ids.decay}, kNarrow) : Knobs({ids.decay}),
                          Knobs({ids.curve, ids.hits, ids.gap, ids.bounce}, kNarrow));
    Watch(ids.hits, [this, &ids](float hits) {
      for (const char* id : {ids.gap, ids.bounce})
        KnobFor(id).SetUnused(hits < 1.5f ? "One hit" : "");
    });
    return knobs;
  }

  std::unique_ptr<audio::Section> Card(size_t layer, Controls source) {
    auto card = Across(
        3, Titled(kLayerNames[layer], Together(std::move(source), Knobs({id::kLevels[layer]}),
                                               Stages(id::kContour[layer]))));
    // To the others, for whoever can't click on a ramp.
    std::vector<std::unique_ptr<audio::Key>> keys;
    for (size_t to = 0; to < kLayers; ++to) {
      const juce::String name(kLayerNames[to]);
      const auto picture = [draw = PictureOf(to), here = to == layer](juce::Graphics& g,
                                                                      juce::Rectangle<int> area) {
        if (here) g.setColour(kDusk.blue);
        const auto middle = area.getCentre().toFloat();
        g.addTransform(juce::AffineTransform::scale(0.7f, 0.7f, middle.x, middle.y));
        draw(g, area);
      };
      keys.push_back(std::make_unique<audio::Key>("layer " + name, "Edit " + name, picture,
                                                  [this, to] { Edit(to); }));
    }
    card->AddKeys(std::move(keys));
    return card;
  }

  juce::AudioProcessorValueTreeState& state_;
  size_t& picked_;
  Ramps ramps_;
  std::vector<std::unique_ptr<juce::ParameterAttachment>> watches_;
};

}  // namespace

std::unique_ptr<juce::AudioProcessorEditor> CreateEditor(juce::AudioProcessorValueTreeState& state,
                                                         audio::Presets& presets,
                                                         const Played& played, size_t& picked) {
  return std::make_unique<Editor>(state, presets, played, picked);
}

}  // namespace trucks
