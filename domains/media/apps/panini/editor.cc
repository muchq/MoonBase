#include "domains/media/apps/galah/editor.h"

#include <cmath>
#include <memory>
#include <utility>
#include <vector>

#include "domains/media/apps/galah/bird.h"
#include "domains/media/apps/galah/parameters.h"
#include "domains/media/apps/galah/poster.h"
#include "domains/media/apps/galah/scene.h"
#include "domains/media/libs/audio/ui/editor.h"

namespace galah {
namespace {

using audio::look::kGrid;
using audio::look::Theme;

// The end of a hot day, a long way inland.
const Theme kDusk = [] {
  Theme theme = audio::look::kDay;
  theme.ink = juce::Colour(0xff2a1626);
  theme.muted = juce::Colour(0xff634353);
  theme.track = juce::Colour(0xffe3c6bd);
  theme.blue = juce::Colour(0xffb32a58);
  theme.menu = juce::Colour(0xfffdf1e8);
  theme.panel = juce::Colour(0x99fff1e6);
  theme.card = juce::Colour(0xc8fff6ef);
  theme.well = juce::Colour(0x4de0b4a4);
  theme.key_down = juce::Colour(0xb3f8cfd6);
  theme.knob = juce::Colour(0xfff7e2d4);
  return theme;
}();

struct Art {
  // Upright, so its right edge is the top of the sky.
  audio::look::Backdrop backdrop{kDusk, [] {
                                   juce::Image dusk(juce::Image::RGB, 180, 320, true);
                                   juce::Graphics g(dusk);
                                   juce::ColourGradient light(juce::Colour(0xff8f8fd0), 180.0f,
                                                              0.0f, juce::Colour(0xffd9825a), 0.0f,
                                                              0.0f, false);
                                   light.addColour(0.22, juce::Colour(0xffd3a5d3));
                                   light.addColour(0.42, juce::Colour(0xfff6b7b4));
                                   light.addColour(0.62, juce::Colour(0xffffd19c));
                                   light.addColour(0.70, juce::Colour(0xffffdf9f));
                                   g.setGradientFill(light);
                                   g.fillAll();
                                   return dusk;
                                 }};
};
// Here first, for the base below to draw with.
struct HoldsArt {
  const juce::SharedResourcePointer<Art> art_;
};

// A galah on a wire.
audio::Sketch OnAWire() {
  return [](juce::Graphics& g, juce::Rectangle<int> area) {
    const auto box = area.toFloat();
    juce::Path bird;
    bird.setUsingNonZeroWinding(true);
    const auto at = [&](float x, float y) { return box.getRelativePoint(x, y); };
    const auto blob = [&](float x, float y, float wide, float high, float turn) {
      juce::Path path;
      path.addEllipse(-wide / 2.0f, -high / 2.0f, wide, high);
      path.applyTransform(juce::AffineTransform::rotation(turn)
                              .translated(x, y)
                              .scaled(box.getWidth(), box.getHeight())
                              .translated(box.getPosition()));
      bird.addPath(path);
    };
    blob(0.47f, 0.52f, 0.42f, 0.58f, 0.45f);
    blob(0.61f, 0.25f, 0.34f, 0.31f, 0.0f);
    juce::Path parts;
    parts.startNewSubPath(at(0.42f, 0.56f));  // Its tail.
    parts.lineTo(at(0.06f, 0.96f));
    parts.lineTo(at(0.2f, 0.99f));
    parts.lineTo(at(0.54f, 0.72f));
    parts.closeSubPath();
    parts.startNewSubPath(at(0.47f, 0.22f));  // Its crest.
    parts.quadraticTo(at(0.4f, 0.06f), at(0.5f, 0.0f));
    parts.quadraticTo(at(0.55f, 0.08f), at(0.72f, 0.13f));
    parts.closeSubPath();
    parts.startNewSubPath(at(0.72f, 0.17f));  // Its beak.
    parts.quadraticTo(at(0.96f, 0.16f), at(0.9f, 0.4f));
    parts.quadraticTo(at(0.84f, 0.32f), at(0.72f, 0.34f));
    parts.closeSubPath();
    parts.addRectangle(juce::Rectangle<float>(at(0.0f, 0.79f), at(1.0f, 0.86f)));
    bird.addPath(parts);
    // Its eye is a hole.
    g.saveState();
    juce::Path eye;
    eye.addRectangle(box);
    eye.addEllipse(juce::Rectangle(0.09f, 0.09f).withCentre({0.66f, 0.22f}) * box.getWidth() +
                   box.getPosition());
    eye.setUsingNonZeroWinding(false);
    g.reduceClipRegion(eye);
    g.fillPath(bird);
    g.restoreState();
  };
}

// As it is on the wire: a bump, a step, or a slope down to the ground.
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
            .invitation = "Drag a bird to shape the sound, or click a number to type one",
            .sources = {},
            .routes = {},
            .mark = OnAWire(),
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

}  // namespace galah
