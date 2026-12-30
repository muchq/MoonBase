#include "domains/media/apps/belfry/editor.h"

#include "domains/media/apps/belfry/night.h"
#include "domains/media/apps/belfry/parameters.h"
#include "domains/media/apps/belfry/poster.h"
#include "domains/media/libs/audio/ui/editor.h"

namespace belfry {
namespace {

using audio::look::kGrid;
using audio::look::Theme;

// Inside the tower after dark: cards of dressed stone, and knobs turned from bell metal.
const Theme kTower = [] {
  Theme theme = audio::look::kNight;
  theme.ink = kParchment;
  theme.muted = juce::Colour(0xffd3c8dc);
  theme.track = juce::Colour(0xff4d4060);
  theme.blue = kGlowworm;
  theme.name = kInk;
  theme.menu = juce::Colour(0xff2a1f3a);
  theme.edge = juce::Colour(0xff0c0714);
  theme.panel = juce::Colour(0x40120b1c);
  theme.card = juce::Colour(0xb82b2039);
  theme.well = juce::Colour(0x80120b1c);
  theme.key = juce::Colour(0xff40324f);
  theme.key_down = juce::Colour(0xff20162c);
  theme.knob = juce::Colour(0xff7b6a88);
  theme.caps = {kBronze, juce::Colour(0xff74c2ab), juce::Colour(0xffc58fdc)};
  theme.glow = {};
  theme.draw_cap = Turned;
  theme.draw_key = Stone;
  return theme;
}();

struct Art {
  audio::look::Backdrop backdrop{kTower, [] { return Masonry(540, 960); }};
  const juce::Image moon =
      audio::MoonPicture(6 * kGrid, kParchment, juce::Colour(0xff6a4a7a), 1.0f);
};
// Here first, for the base below to draw with.
struct HoldsArt {
  const juce::SharedResourcePointer<Art> art_;
};

// A bat, wings up.
audio::Sketch Mark() {
  return [](juce::Graphics& g, juce::Rectangle<int> area) {
    const auto box = area.toFloat();
    g.fillPath(BatPath(0.6f), juce::AffineTransform::scale(box.getWidth())
                                  .translated(box.getCentre().translated(0.0f, 1.0f)));
  };
}

class Editor final : private HoldsArt, public audio::Editor {
 public:
  Editor(juce::AudioProcessorValueTreeState& state, audio::Presets& presets, Meter& meter)
      : audio::Editor({
            .state = state,
            .presets = presets,
            .backdrop = art_->backdrop,
            .window_height = 36 * kGrid,
            .invitation = "Pull the bell for the size, or the moon for the decay",
            .sources = {},
            .routes = {},
            .mark = Mark(),
            .poster = AboutPoster(),
        }),
        scene_(state, meter, art_->backdrop, art_->moon) {
    scene_.on_hint = [this](const juce::String& text) { Hint(text); };
    AddRow(Titled("Tower", Knobs({id::kSize, id::kDecay, id::kPreDelay})),
           Titled("Tail", Knobs({id::kDamping, id::kLowCut, id::kFlutter, id::kBats})),
           Titled("Output", Knobs({id::kWidth, id::kMix})));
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

}  // namespace belfry
