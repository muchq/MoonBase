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

// Two sides in line with what it works on: both, what they share, or what sets them apart.
audio::Sketch Spread(size_t channel) {
  return [channel](juce::Graphics& g, juce::Rectangle<int> area) {
    const auto middle = area.toFloat().getCentre();
    constexpr float kTall = 2.0f * kGrid, kThick = audio::look::kStroke;
    const auto bar = [&](float x, float tall, bool lit) {
      const juce::Graphics::ScopedSaveState saved(g);
      if (!lit) g.setOpacity(0.3f);
      g.fillRoundedRectangle(
          juce::Rectangle<float>(kThick * 1.5f, tall).withCentre(middle.translated(x, 0.0f)),
          0.75f * kThick);
    };
    bar(0.0f, kTall, channel != 2);
    for (float x : {-1.0f, 1.0f}) bar(x * kGrid, 0.7f * kTall, channel != 1);
  };
}

class Editor final : private HoldsArt, public audio::Editor {
 public:
  Editor(juce::AudioProcessorValueTreeState& state, audio::Presets& presets,
         const audio::Recent& recent, const Moves& moves)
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
        scene_(state, recent, moves, art_->backdrop) {
    scene_.on_hint = [this](const juce::String& text) { Hint(text); };
    scene_.on_mono = [this](bool mono) {
      for (audio::Control* channel : channels_) channel->SetUnused(mono ? "Mono" : "");
    };
    AddRow(CardFor(kBands[0]), CardFor(kBands[1]));
    AddRow(CardFor(kBands[2]), CardFor(kBands[3]),
           Titled("Output", Knobs({kOutput}, audio::kNarrow)));
    for (const auto& ids : kBands) {
      const auto refresh = [this, &state, &ids](float) {
        const auto value = [&state](const char* id) {
          return state.getParameter(id)->convertFrom0to1(state.getParameter(id)->getValue());
        };
        const bool cuts =
            ids.shape != nullptr &&
            audio::IsCut(kKinds[static_cast<size_t>(std::lround(value(ids.shape)))].low);
        KnobFor(ids.gain).SetUnused(cuts ? "Cut" : "");
        KnobFor(ids.range).SetUnused(cuts ? "Cut" : "");
        KnobFor(ids.threshold).SetUnused(cuts ? "Cut" : value(ids.range) == 0.0f ? "No range" : "");
      };
      for (const char* id : {ids.shape, ids.range})
        if (id != nullptr)
          unused_.push_back(
              std::make_unique<juce::ParameterAttachment>(*state.getParameter(id), refresh));
      refresh(0.0f);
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
    std::vector<audio::Sketch> spreads;
    for (size_t i = 0; i < kChannels.size(); ++i) spreads.push_back(Spread(i));
    controls.push_back(Drop(ids.channel, audio::Dropdown::kWidth, std::move(spreads)));
    channels_.push_back(controls.back().get());
    auto card = Titled(
        ids.name,
        Together(std::move(controls),
                 Knobs({ids.freq, ids.gain, ids.width, ids.range, ids.threshold}, audio::kNarrow),
                 Pick(ids.on, audio::Picker::kNumber, {audio::Words("Off"), audio::Words("On")})));
    card->dot = kBandColours[static_cast<size_t>(&ids - kBands.data())];
    return card;
  }

  Scene scene_;
  std::vector<audio::Control*> channels_;
  std::vector<std::unique_ptr<juce::ParameterAttachment>> unused_;
};

}  // namespace

std::unique_ptr<juce::AudioProcessorEditor> CreateEditor(juce::AudioProcessorValueTreeState& state,
                                                         audio::Presets& presets,
                                                         const audio::Recent& recent,
                                                         const Moves& moves) {
  return std::make_unique<Editor>(state, presets, recent, moves);
}

}  // namespace panini
