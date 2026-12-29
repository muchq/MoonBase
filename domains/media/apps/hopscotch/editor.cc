#include "domains/media/apps/hopscotch/editor.h"

#include <utility>
#include <vector>

#include "domains/media/apps/hopscotch/chalk.h"
#include "domains/media/apps/hopscotch/parameters.h"
#include "domains/media/apps/hopscotch/poster.h"
#include "domains/media/libs/audio/ui/editor.h"

namespace hopscotch {
namespace {

using audio::look::kGrid;
using audio::look::Theme;

// A playground after lunch: slate cards on tarmac, and a stick of chalk for each.
const Theme kPlayground = [] {
  Theme theme = audio::look::kNight;
  theme.ink = kWhite;
  theme.muted = juce::Colour(0xffcdd3d2);
  theme.track = juce::Colour(0xff4c5558);
  theme.blue = kSticks[0];
  theme.name = juce::Colour(0xff1b2123);
  theme.menu = juce::Colour(0xff252c2f);
  theme.edge = juce::Colour(0xff0d1011);
  theme.panel = juce::Colour(0x40101416);
  theme.card = juce::Colour(0xb8262e31);
  theme.well = juce::Colour(0x8010151a);
  theme.key = juce::Colour(0xff39454a);
  theme.key_down = juce::Colour(0xff1c2326);
  theme.knob = juce::Colour(0xff6b777a);
  theme.caps = {kSticks[1], kSticks[2], kSticks[3]};
  theme.glow = {};
  theme.draw_cap = Cap;
  theme.draw_key = Slate;
  return theme;
}();

struct Art {
  audio::look::Backdrop backdrop{kPlayground, [] { return Tarmac(540, 960); }};
};
// Here first, for the base below to draw with.
struct HoldsArt {
  const juce::SharedResourcePointer<Art> art_;
};

// Three squares, each smaller than the last, and a stone over them.
audio::Sketch Squares() {
  return [](juce::Graphics& g, juce::Rectangle<int> area) {
    const auto box = area.toFloat();
    const auto part = [&](float x, float y, float size) {
      return box.getProportion(juce::Rectangle<float>(size, size).withCentre({x, y}));
    };
    for (const auto& [x, size] : {std::pair(0.23f, 0.46f), {0.64f, 0.28f}, {0.92f, 0.16f}})
      g.fillRoundedRectangle(part(x, 0.95f - size / 2.0f, size), 0.05f * box.getWidth());
    g.fillEllipse(part(0.5f, 0.2f, 0.26f));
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
            .invitation = "Drag the first square for the time, or the stone for the feedback",
            .sources = {},
            .routes = {},
            .mark = Squares(),
            .poster = AboutPoster(),
        }),
        scene_(state, meter, art_->backdrop),
        synced_(*state.getParameter(id::kNote), [this](float note) {
          KnobFor(id::kTime).SetUnused(note >= 0.5f ? "Synced" : "");
        }) {
    scene_.on_hint = [this](const juce::String& text) { Hint(text); };
    std::vector<audio::Sketch> notes{audio::Words("Off")};
    for (const auto& note : kNotes) notes.push_back(audio::Words(note.label));
    AddRow(Titled("Timing",
                  Together(Drop(id::kNote, 10 * kGrid, std::move(notes)), Knobs({id::kTime}))),
           Titled("Repeats", Together(Knobs({id::kFeedback, id::kLowCut, id::kHighCut}),
                                      Pick(id::kPingPong, 5 * kGrid,
                                           {audio::Words("Off"), audio::Words("On")}))),
           Titled("Output", Knobs({id::kMix})));
    synced_.sendInitialUpdate();
    Finish(scene_);
  }

 private:
  Scene scene_;
  juce::ParameterAttachment synced_;
};

}  // namespace

std::unique_ptr<juce::AudioProcessorEditor> CreateEditor(juce::AudioProcessorValueTreeState& state,
                                                         audio::Presets& presets, Meter& meter) {
  return std::make_unique<Editor>(state, presets, meter);
}

}  // namespace hopscotch
