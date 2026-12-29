#include "domains/media/apps/squish/editor.h"

#include <utility>

#include "domains/media/apps/squish/parameters.h"
#include "domains/media/apps/squish/poster.h"
#include "domains/media/libs/audio/ui/editor.h"
#include "domains/media/libs/audio/ui/space.h"

namespace squish {
namespace {

using audio::look::kGrid;

struct Art {
  const juce::SharedResourcePointer<audio::DaySpace> space;
  const juce::Image moon =
      audio::MoonPicture(240, juce::Colour(0xfffffaf0), juce::Colour(0xff54488f), 0.62f);
};
// Here first, for the base below to draw with.
struct HoldsArt {
  const juce::SharedResourcePointer<Art> art_;
};

// A full moon with craters, under a weight.
audio::Sketch SquishedMoon() {
  return [](juce::Graphics& g, juce::Rectangle<int> area) {
    const auto box = area.toFloat();
    const auto part = [&](float x, float y, float width, float height) {
      return box.getProportion(juce::Rectangle<float>(width, height).withCentre({x, y}));
    };
    g.fillRoundedRectangle(part(0.5f, 0.11f, 0.7f, 0.12f), 0.06f * box.getHeight());
    juce::Path moon;
    moon.setUsingNonZeroWinding(false);
    moon.addEllipse(part(0.5f, 0.62f, 1.0f, 0.62f));
    moon.addEllipse(part(0.33f, 0.53f, 0.2f, 0.13f));
    moon.addEllipse(part(0.62f, 0.72f, 0.26f, 0.16f));
    moon.addEllipse(part(0.7f, 0.48f, 0.12f, 0.08f));
    g.fillPath(moon);
  };
}

class Editor final : private HoldsArt, public audio::Editor {
 public:
  Editor(juce::AudioProcessorValueTreeState& state, audio::Presets& presets, Meter& meter)
      : audio::Editor({
            .state = state,
            .presets = presets,
            .backdrop = art_->space->nebula,
            .window_height = 34 * kGrid,
            .invitation = "Drag the line for the threshold, or the end of the curve for the ratio",
            .sources = {},
            .routes = {},
            .mark = SquishedMoon(),
            .poster = AboutPoster(*art_->space),
        }),
        scene_(state, meter, *art_->space, art_->moon) {
    scene_.on_hint = [this](const juce::String& text) { Hint(text); };
    auto listens = Together(
        Pick(id::kSidechain, audio::Picker::kNumber, {audio::Words("Off"), audio::Words("On")}),
        Knobs({id::kLowCut}));
    AddRow(Titled("Squeeze", Knobs({id::kThreshold, id::kRatio, id::kKnee})),
           Titled("Timing", Knobs({id::kAttack, id::kRelease})),
           Titled("Listening", std::move(listens)),
           Titled("Output", Knobs({id::kMakeup, id::kMix})));
    Finish(scene_);
  }

 private:
  Scene scene_;
};

}  // namespace

std::unique_ptr<juce::AudioProcessorEditor> CreateEditor(juce::AudioProcessorValueTreeState& state,
                                                         audio::Presets& presets, Meter& meter) {
  return std::make_unique<Editor>(state, presets, meter);
}

}  // namespace squish
