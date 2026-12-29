#include "domains/media/apps/panini/editor.h"

#include <cmath>
#include <memory>
#include <utility>
#include <vector>

#include "domains/media/apps/panini/food.h"
#include "domains/media/apps/panini/parameters.h"
#include "domains/media/apps/panini/poster.h"
#include "domains/media/apps/panini/scene.h"
#include "domains/media/libs/audio/ui/editor.h"

namespace panini {
namespace {

using audio::look::kGrid;
using audio::look::Theme;

// A small kitchen with green tiles.
const Theme kTrattoria = [] {
  Theme theme = audio::look::kDay;
  theme.ink = juce::Colour(0xff2b1a12);
  theme.muted = juce::Colour(0xff5d4a3c);
  theme.track = juce::Colour(0xffddceb4);
  theme.blue = juce::Colour(0xffb5301c);
  theme.menu = juce::Colour(0xfffbf5e6);
  theme.panel = juce::Colour(0x99fdf6e6);
  theme.card = juce::Colour(0xc8fffaee);
  theme.well = juce::Colour(0x4dcdbf98);
  theme.key_down = juce::Colour(0xb3f7d3c4);
  theme.knob = juce::Colour(0xfff3e6cc);
  return theme;
}();

struct Art {
  // Upright, so its right edge is the top of the sky.
  audio::look::Backdrop backdrop{kTrattoria, [] {
                                   juce::Image tiles(juce::Image::RGB, 180, 320, true);
                                   juce::Graphics g(tiles);
                                   juce::ColourGradient light(juce::Colour(0xff86bda6), 180.0f,
                                                              0.0f, juce::Colour(0xffcf8d55), 0.0f,
                                                              0.0f, false);
                                   light.addColour(0.35, juce::Colour(0xffc3dcc0));
                                   light.addColour(0.6, juce::Colour(0xfff6ecc9));
                                   light.addColour(0.8, juce::Colour(0xfff3d49a));
                                   g.setGradientFill(light);
                                   g.fillAll();
                                   return tiles;
                                 }};
};
// Here first, for the base below to draw with.
struct HoldsArt {
  const juce::SharedResourcePointer<Art> art_;
};

// Toasted, with what is in it showing and some of the cheese getting out.
audio::Sketch Sandwich() {
  return [](juce::Graphics& g, juce::Rectangle<int> area) {
    const auto box = area.toFloat();
    const auto part = [&](float x, float y, float wide, float high) {
      return box.getProportion(juce::Rectangle<float>(x, y, wide, high));
    };
    const float side = box.getWidth();
    juce::Path panini;
    panini.addRoundedRectangle(part(0.03f, 0.16f, 0.94f, 0.66f), 0.2f * side);
    panini.addRoundedRectangle(part(0.6f, 0.5f, 0.13f, 0.47f), 0.065f * side);
    juce::Path gaps;
    gaps.addRectangle(box);
    for (const auto& gap : {part(0.11f, 0.45f, 0.78f, 0.05f), part(0.11f, 0.58f, 0.46f, 0.05f)})
      gaps.addRoundedRectangle(gap, 0.02f * side);
    for (float x : {0.24f, 0.46f, 0.68f})
      gaps.addLineSegment({box.getRelativePoint(x, 0.37f), box.getRelativePoint(x + 0.09f, 0.23f)},
                          0.055f * side);
    gaps.setUsingNonZeroWinding(false);
    const juce::Graphics::ScopedSaveState saved(g);
    g.reduceClipRegion(gaps);
    g.fillPath(panini);
  };
}

// As it is in the picture: a bump, a step, or a slope down to the ground.
audio::Sketch Bend(bool low, size_t kind) {
  const auto level = [kind](float x) {  // Up to 1, for x from the end that bends.
    if (kind == 0) return 0.25f + 0.75f * std::exp(-30.0f * (x - 0.4f) * (x - 0.4f));
    if (kind == 1) return 0.5f - 0.38f * std::tanh(9.0f * (x - 0.42f));
    const float slope = 2.2f * std::exp2(static_cast<float>(kind) - 2.0f);
    return 0.75f - 0.1f * std::log1p(std::exp(10.0f * slope * (0.45f - x)));
  };
  return [=](juce::Graphics& g, juce::Rectangle<int> area) {
    const auto box = area.toFloat().withSizeKeepingCentre(3.0f * kGrid, 2.0f * kGrid);
    constexpr int kSteps = 96;
    juce::Path path;
    for (int i = kSteps; i >= 0; --i) {
      const float x = static_cast<float>(i) / kSteps, y = level(x);
      const auto point = box.getRelativePoint(low ? x : 1.0f - x, 1.0f - std::max(y, 0.0f));
      i == kSteps ? path.startNewSubPath(point) : path.lineTo(point);
      if (y < 0.0f) break;
    }
    g.strokePath(path, juce::PathStrokeType(audio::look::kStroke, juce::PathStrokeType::curved,
                                            juce::PathStrokeType::rounded));
  };
}

class Editor final : private HoldsArt, public audio::Editor {
 public:
  Editor(juce::AudioProcessorValueTreeState& state, audio::Presets& presets,
         const audio::Recent& recent)
      : audio::Editor({
            .state = state,
            .presets = presets,
            .backdrop = art_->backdrop,
            .window_height = 38 * kGrid,
            .invitation = "Drag one to shape the sound, or click a number to type one",
            .sources = {},
            .routes = {},
            .mark = Sandwich(),
            .poster = AboutPoster(),
        }),
        scene_(state, recent, art_->backdrop) {
    scene_.on_hint = [this](const juce::String& text) { Hint(text); };
    AddRow(CardFor(kBands[0]), CardFor(kBands[1]));
    AddRow(CardFor(kBands[2]), CardFor(kBands[3]), Titled("All", Knobs({kOutput}, audio::kNarrow)));
    for (const auto& ids : kBands) {
      if (ids.shape == nullptr) continue;
      auto& cut = *cuts_.emplace_back(std::make_unique<juce::ParameterAttachment>(
          *state.getParameter(ids.shape), [this, &ids](float kind) {
            const bool cuts = IsCut(kKinds[static_cast<size_t>(std::lround(kind))].low);
            KnobFor(ids.gain).SetUnused(cuts ? "Cut" : "");
          }));
      cut.sendInitialUpdate();
    }
    Finish(scene_);
  }

 private:
  std::unique_ptr<audio::Section> CardFor(const BandIds& ids) {
    Controls controls;
    if (ids.shape != nullptr) {
      std::vector<audio::Sketch> bends;
      for (size_t i = 0; i < kKinds.size(); ++i) bends.push_back(Bend(&ids == &kBands[0], i));
      controls.push_back(Drop(ids.shape, audio::Dropdown::kWidth, std::move(bends)));
    }
    return Titled(
        ids.name,
        Together(std::move(controls), Knobs({ids.freq, ids.gain, ids.width}, audio::kNarrow),
                 Pick(ids.on, audio::Picker::kNumber, {audio::Words("Off"), audio::Words("On")})));
  }

  Scene scene_;
  std::vector<std::unique_ptr<juce::ParameterAttachment>> cuts_;
};

}  // namespace

std::unique_ptr<juce::AudioProcessorEditor> CreateEditor(juce::AudioProcessorValueTreeState& state,
                                                         audio::Presets& presets,
                                                         const audio::Recent& recent) {
  return std::make_unique<Editor>(state, presets, recent);
}

}  // namespace panini
