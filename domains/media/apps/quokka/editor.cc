#include "domains/media/apps/quokka/editor.h"

#include <utility>

#include "domains/media/apps/quokka/parameters.h"
#include "domains/media/apps/quokka/poster.h"
#include "domains/media/libs/audio/ui/editor.h"

namespace quokka {
namespace {

using audio::look::kGrid;
using audio::look::Theme;

// Rottnest Island, where the quokkas are: sand, scrub and a bright sea.
const Theme kShore = [] {
  Theme theme = audio::look::kDay;
  theme.ink = juce::Colour(0xff2b1d12);
  theme.muted = juce::Colour(0xff5f4a38);
  theme.track = juce::Colour(0xffd9c9ae);
  theme.blue = juce::Colour(0xff00707f);
  theme.menu = juce::Colour(0xfffaf3e6);
  theme.panel = juce::Colour(0x99fff6e4);
  theme.card = juce::Colour(0xc4fff8ea);
  theme.well = juce::Colour(0x4dd9c29a);
  theme.key_down = juce::Colour(0xb3cfe9e6);
  theme.knob = juce::Colour(0xfff3e3c8);
  return theme;
}();

struct Art {
  // Upright, so its right edge is the top of the sky.
  audio::look::Backdrop backdrop{kShore, [] {
                                   juce::Image shore(juce::Image::RGB, 180, 320, true);
                                   juce::Graphics g(shore);
                                   juce::ColourGradient light(juce::Colour(0xff58b6e8), 180.0f,
                                                              0.0f, juce::Colour(0xffe2bd7f), 0.0f,
                                                              0.0f, false);
                                   light.addColour(0.50, juce::Colour(0xffc9ecf2));
                                   light.addColour(0.51, juce::Colour(0xff1fa3b5));
                                   light.addColour(0.62, juce::Colour(0xff6ed3c8));
                                   light.addColour(0.65, juce::Colour(0xfff6e6c3));
                                   g.setGradientFill(light);
                                   g.fillAll();
                                   return shore;
                                 }};
};
// Here first, for the base below to draw with.
struct HoldsArt {
  const juce::SharedResourcePointer<Art> art_;
};

// A full moon with ears, and holes for the rest of it.
audio::Sketch Face() {
  return [](juce::Graphics& g, juce::Rectangle<int> area) {
    const auto box = area.toFloat();
    const auto circle = [&](float x, float y, float radius) {
      return juce::Rectangle<float>(2.0f * radius, 2.0f * radius).withCentre({x, y}) *
                 box.getWidth() +
             box.getPosition();
    };
    juce::Path face;
    face.setUsingNonZeroWinding(false);
    face.addEllipse(circle(0.5f, 0.56f, 0.42f));
    for (float side : {-1.0f, 1.0f}) {
      g.fillEllipse(circle(0.5f + side * 0.31f, 0.17f, 0.15f));
      face.addEllipse(circle(0.5f + side * 0.2f, 0.5f, 0.055f));
    }
    face.addEllipse(circle(0.5f, 0.63f, 0.075f));
    juce::Path smile;
    smile.startNewSubPath(box.getRelativePoint(0.32f, 0.71f));
    smile.quadraticTo(box.getRelativePoint(0.5f, 0.92f), box.getRelativePoint(0.68f, 0.71f));
    juce::PathStrokeType(1.25f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)
        .createStrokedPath(smile, smile);
    face.addPath(smile);
    g.fillPath(face);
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
            .invitation = "Drag the quokka up for louder, or the beam to set the ceiling",
            .sources = {},
            .routes = {},
            .mark = Face(),
            .poster = AboutPoster(),
        }),
        scene_(state, meter, art_->backdrop),
        auto_(*state.getParameter(id::kAuto),
              [this](float on) { KnobFor(id::kRelease).SetUnused(on >= 0.5f ? "Auto" : ""); }) {
    scene_.on_hint = [this](const juce::String& text) { Hint(text); };
    auto release = Knobs({id::kRelease});
    release.push_back(
        Pick(id::kAuto, audio::Picker::kNumber, {audio::Words("Off"), audio::Words("On")}));
    AddRow(Titled("Loudness", Knobs({id::kThreshold, id::kCeiling})),
           Titled("Letting go", std::move(release)));
    auto_.sendInitialUpdate();
    Finish(scene_);
  }

 private:
  Scene scene_;
  juce::ParameterAttachment auto_;
};

}  // namespace

std::unique_ptr<juce::AudioProcessorEditor> CreateEditor(juce::AudioProcessorValueTreeState& state,
                                                         audio::Presets& presets, Meter& meter) {
  return std::make_unique<Editor>(state, presets, meter);
}

}  // namespace quokka
