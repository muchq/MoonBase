#include "domains/media/apps/squish/editor.h"

#include <utility>

#include "domains/media/apps/squish/parameters.h"
#include "domains/media/apps/squish/poster.h"
#include "domains/media/libs/audio/ui/editor.h"

namespace squish {
namespace {

using audio::look::kGrid;
using audio::look::Theme;

// A cake shop: icing, cream and mint, with jam for whatever is set.
const Theme kCakeShop = [] {
  Theme theme = audio::look::kDay;
  theme.ink = kPlum;
  theme.muted = juce::Colour(0xff6b3a52);
  theme.track = juce::Colour(0xffe6c3cf);
  theme.blue = juce::Colour(0xffb01245);
  theme.menu = juce::Colour(0xfffff4f2);
  theme.panel = juce::Colour(0x99fff1f3);
  theme.card = juce::Colour(0xc4fff8f3);
  theme.well = juce::Colour(0x4de0a9ba);
  theme.key_down = juce::Colour(0xb3ffd9e2);
  theme.knob = juce::Colour(0xfffbd3df);
  return theme;
}();

struct Art {
  // Upright, so its right edge is the top.
  audio::look::Backdrop backdrop{kCakeShop, [] {
                                   juce::Image shop(juce::Image::RGB, 180, 320, true);
                                   juce::Graphics g(shop);
                                   juce::ColourGradient light(juce::Colour(0xffa8e0cd), 180.0f,
                                                              0.0f, juce::Colour(0xffefb0c4), 0.0f,
                                                              0.0f, false);
                                   light.addColour(0.45, juce::Colour(0xffd9f0e6));
                                   light.addColour(0.7, juce::Colour(0xfffbdde4));
                                   g.setGradientFill(light);
                                   g.fillAll();
                                   return shop;
                                 }};
};
// Here first, for the base below to draw with.
struct HoldsArt {
  const juce::SharedResourcePointer<Art> art_;
};

// A full moon under a weight, and holes for its face.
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
    for (float side : {-1.0f, 1.0f}) moon.addEllipse(part(0.5f + side * 0.2f, 0.53f, 0.1f, 0.13f));
    juce::Path smile;
    smile.startNewSubPath(box.getRelativePoint(0.34f, 0.7f));
    smile.quadraticTo(box.getRelativePoint(0.5f, 0.86f), box.getRelativePoint(0.66f, 0.7f));
    juce::PathStrokeType(1.25f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)
        .createStrokedPath(smile, smile);
    moon.addPath(smile);
    g.fillPath(moon);
  };
}

class Editor final : private HoldsArt, public audio::Editor {
 public:
  Editor(juce::AudioProcessorValueTreeState& state, audio::Presets& presets, Meter& meter)
      : audio::Editor({
            .state = state,
            .presets = presets,
            .backdrop = art_->backdrop,
            .window_height = 34 * kGrid,
            .invitation = "Drag the line for the threshold, or the end of the curve for the ratio",
            .sources = {},
            .routes = {},
            .mark = SquishedMoon(),
            .poster = AboutPoster(),
        }),
        scene_(state, meter, art_->backdrop) {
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
