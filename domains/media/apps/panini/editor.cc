#include "domains/media/apps/panini/editor.h"

#include <cmath>
#include <memory>
#include <utility>
#include <vector>

#include "domains/media/apps/panini/colours.h"
#include "domains/media/apps/panini/parameters.h"
#include "domains/media/apps/panini/poster.h"
#include "domains/media/apps/panini/scene.h"
#include "domains/media/libs/audio/ui/editor.h"

namespace panini {
namespace {

using audio::look::kGrid;
using audio::look::Theme;

const Theme kTheme = [] {
  Theme theme = audio::look::kDay;
  theme.ink = kInk;
  theme.muted = juce::Colour(0xff5a524a);
  theme.track = juce::Colour(0xffd5ccbd);
  theme.blue = juce::Colour(0xff96500f);
  theme.menu = juce::Colour(0xfff9f6ef);
  theme.panel = juce::Colour(0x99fbf8f1);
  theme.card = juce::Colour(0xd0fdfbf7);
  theme.well = juce::Colour(0x4dbdb19c);
  theme.key_down = juce::Colour(0xb3ecd9bd);
  theme.knob = juce::Colour(0xffefe9de);
  return theme;
}();

struct Art {
  // Upright, so its right edge is the top.
  audio::look::Backdrop backdrop{kTheme, [] {
                                   juce::Image paper(juce::Image::RGB, 180, 320, true);
                                   juce::Graphics g(paper);
                                   g.setGradientFill({juce::Colour(0xfff0ede7), 180.0f, 0.0f,
                                                      juce::Colour(0xffdfd9ce), 0.0f, 0.0f, false});
                                   g.fillAll();
                                   return paper;
                                 }};
};
// Here first, for the base below to draw with.
struct HoldsArt {
  const juce::SharedResourcePointer<Art> art_;
};

// Two halves, with a curve between.
audio::Sketch Mark() {
  return [](juce::Graphics& g, juce::Rectangle<int> area) {
    const auto box = area.toFloat();
    const float side = box.getWidth();
    juce::Path curve;
    curve.startNewSubPath(box.getRelativePoint(-0.1f, 0.6f));
    curve.lineTo(box.getRelativePoint(0.2f, 0.6f));
    curve.cubicTo(box.getRelativePoint(0.44f, 0.6f), box.getRelativePoint(0.4f, 0.36f),
                  box.getRelativePoint(0.58f, 0.36f));
    curve.cubicTo(box.getRelativePoint(0.76f, 0.36f), box.getRelativePoint(0.72f, 0.6f),
                  box.getRelativePoint(0.96f, 0.6f));
    curve.lineTo(box.getRelativePoint(1.1f, 0.6f));
    juce::Path gap;
    juce::PathStrokeType(0.12f * side).createStrokedPath(gap, curve);
    juce::Path around;
    around.addRectangle(box.expanded(side));
    around.addPath(gap);
    around.setUsingNonZeroWinding(false);
    const juce::Graphics::ScopedSaveState saved(g);
    g.reduceClipRegion(around);
    g.fillRoundedRectangle(box.reduced(0.04f * side), 0.24f * side);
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
            .invitation = "Drag a point to shape the sound, or click a number to type one",
            .sources = {},
            .routes = {},
            .mark = Mark(),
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
            const bool cuts = audio::IsCut(kKinds[static_cast<size_t>(std::lround(kind))].low);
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
    auto card = Titled(
        ids.name,
        Together(std::move(controls), Knobs({ids.freq, ids.gain, ids.width}, audio::kNarrow),
                 Pick(ids.on, audio::Picker::kNumber, {audio::Words("Off"), audio::Words("On")})));
    card->dot = kBandColours[static_cast<size_t>(&ids - kBands.data())];
    return card;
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
