#include "domains/media/apps/toasty/editor.h"

#include <utility>
#include <vector>

#include "domains/media/apps/toasty/parameters.h"
#include "domains/media/apps/toasty/poster.h"
#include "domains/media/libs/audio/ui/editor.h"

namespace toasty {
namespace {

using audio::look::kGrid;
using audio::look::Theme;

// A kitchen in the morning.
const Theme kKitchen = [] {
  Theme theme = audio::look::kDay;
  theme.ink = juce::Colour(0xff2f1a10);
  theme.muted = juce::Colour(0xff64493a);
  theme.track = juce::Colour(0xffe3d2ba);
  theme.blue = kEnamel;
  theme.menu = juce::Colour(0xfffdf6ea);
  theme.panel = juce::Colour(0x99fff8ec);
  theme.card = juce::Colour(0xc8fffaf0);
  theme.well = juce::Colour(0x4de0c9a4);
  theme.key_down = juce::Colour(0xb3fbdccb);
  theme.knob = juce::Colour(0xfff8ecd8);
  return theme;
}();

struct Art {
  // Upright, so its right edge is the top.
  audio::look::Backdrop backdrop{kKitchen, [] {
                                   juce::Image wall(juce::Image::RGB, 180, 320, true);
                                   juce::Graphics g(wall);
                                   juce::ColourGradient light(juce::Colour(0xffbfe2da), 180.0f,
                                                              0.0f, juce::Colour(0xffefb98a), 0.0f,
                                                              0.0f, false);
                                   light.addColour(0.45, juce::Colour(0xffe9f1dc));
                                   light.addColour(0.75, juce::Colour(0xfffbe6bd));
                                   g.setGradientFill(light);
                                   g.fillAll();
                                   return wall;
                                 }};
};
// Here first, for the base below to draw with.
struct HoldsArt {
  const juce::SharedResourcePointer<Art> art_;
};

// A slice, with a curve cut out of it.
audio::Sketch SliceWithACurve() {
  return [](juce::Graphics& g, juce::Rectangle<int> area) {
    const auto box = area.toFloat();
    auto slice = SlicePath(box.reduced(0.02f * box.getWidth()));
    slice.setUsingNonZeroWinding(false);
    juce::Path curve;
    curve.startNewSubPath(box.getRelativePoint(0.2f, 0.76f));
    curve.cubicTo(box.getRelativePoint(0.55f, 0.76f), box.getRelativePoint(0.45f, 0.38f),
                  box.getRelativePoint(0.8f, 0.38f));
    juce::PathStrokeType(0.1f * box.getWidth(), juce::PathStrokeType::curved,
                         juce::PathStrokeType::rounded)
        .createStrokedPath(curve, curve);
    slice.addPath(curve);
    g.fillPath(slice);
  };
}

// Each shape as its own curve, driven far enough to tell it from the rest.
std::vector<audio::Sketch> Shapes() {
  std::vector<audio::Sketch> sketches;
  for (size_t i = 0; i < audio::kOverdriveShapes; ++i) {
    const auto shape = static_cast<audio::OverdriveShape>(i);
    const audio::OverdriveCurve curve(shape, shape == audio::OverdriveShape::kFold ? 17.0f : 8.0f,
                                      1.0f);
    sketches.push_back(
        audio::Plot([=](float along) { return 0.85f * curve.At(2.0f * along - 1.0f); }));
  }
  return sketches;
}

class Editor final : private HoldsArt, public audio::Editor {
 public:
  Editor(juce::AudioProcessorValueTreeState& state, audio::Presets& presets, Meter& meter)
      : audio::Editor({
            .state = state,
            .presets = presets,
            .backdrop = art_->backdrop,
            .window_height = 34 * kGrid,
            .invitation = "Push the toaster's lever down for more drive",
            .sources = {},
            .routes = {},
            .mark = SliceWithACurve(),
            .poster = AboutPoster(),
        }),
        scene_(state, meter, art_->backdrop) {
    scene_.on_hint = [this](const juce::String& text) { Hint(text); };
    AddRow(Titled("Heat",
                  Together(Knobs({id::kDrive}), Pick(id::kShape, audio::Picker::kWide, Shapes()))),
           Titled("Finish", Knobs({id::kTone, id::kOutput, id::kMix})));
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

}  // namespace toasty
