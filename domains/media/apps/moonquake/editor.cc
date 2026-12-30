#include "domains/media/apps/moonquake/editor.h"

#include <cmath>
#include <iterator>
#include <memory>
#include <utility>

#include "domains/media/apps/moonquake/poster.h"
#include "domains/media/libs/audio/ui/editor.h"

namespace moonquake {
namespace {

using audio::Cycles;
using audio::Dropdown;
using audio::Picker;
using audio::Words;
using audio::look::kGrid;
using audio::look::Theme;

// Dusk on the moon. The cards that shape a curve have knobs of its colour.
const Theme kDusk = [] {
  Theme theme = audio::look::kNight;
  const juce::Colour loudness(0xff4b8bff);
  theme.caps = {juce::Colour(0xffff6f5e),
                juce::Colour(0xff9be84a),
                juce::Colour(0xffffb53a),
                loudness,
                loudness,
                juce::Colour(0xffd6d3ea)};
  theme.glow = juce::Colour(0xff8f7bff);
  return theme;
}();

struct Art {
  audio::look::Backdrop backdrop{kDusk, [] {
                                   juce::Image sky(juce::Image::RGB, 90, 160, true);
                                   juce::Graphics g(sky);
                                   juce::ColourGradient light(juce::Colour(0xff0b0d2a), 90.0f, 0.0f,
                                                              juce::Colour(0xffb9a7c9), 0.0f, 60.0f,
                                                              false);
                                   light.addColour(0.55, juce::Colour(0xff3a3f86));
                                   g.setGradientFill(light);
                                   g.fillAll();
                                   return sky;
                                 }};
};
// Here first, for the base below to draw with.
struct HoldsArt {
  const juce::SharedResourcePointer<Art> art_;
};

// The glass goes over the paper.
class Window final : public juce::Component {
 public:
  Window(Scope& scope, audio::look::Backdrop& backdrop) : scope_(scope), backdrop_(backdrop) {
    addAndMakeVisible(scope_);
  }

 private:
  void resized() override { scope_.setBounds(getLocalBounds()); }
  void paintOverChildren(juce::Graphics& g) override {
    audio::look::Place(g, backdrop_.Glass(), getLocalBounds());
  }

  Scope& scope_;
  audio::look::Backdrop& backdrop_;
};

class Editor final : private HoldsArt, public audio::Editor {
 public:
  Editor(juce::AudioProcessorValueTreeState& state, audio::Presets& presets, const Struck& struck)
      : audio::Editor({
            .state = state,
            .presets = presets,
            .backdrop = art_->backdrop,
            .window_height = 34 * kGrid,
            .invitation =
                "Drag the corners to shape the next hit. Only Level changes one that is sounding.",
            .sources = {},
            .routes = {},
            .mark = CrackedMoon(),
            .poster = AboutPoster(),
        }),
        scope_(state, struck, kInks),
        window_(scope_, art_->backdrop),
        click_(*state.getParameter(id::kClick),
               [this](float level) {
                 for (const char* id : {id::kClickTone, id::kClickDecay})
                   KnobFor(id).SetUnused(level == 0.0f ? "No click" : "");
               }),
        dip_(*state.getParameter(id::kDipTime), [this](float seconds) {
          for (const char* id : {id::kDipStart, id::kDipLevel, id::kDipRise})
            KnobFor(id).SetUnused(seconds == 0.0f ? "No dip" : "");
        }) {
    scope_.on_hint = [this](const juce::String& text) { Hint(text); };
    // In the order of the theme's caps.
    // Pitch covers Loudness and the left of Dip.
    AddRow(Across(2, Titled("Pitch", Together(Knobs({id::kTune, id::kDrop, id::kDropTime,
                                                     id::kDropCurve, id::kTail}),
                                              Pick(id::kKeyTrack, Picker::kNumber,
                                                   {Words("Off"), Words("On")})))),
           Titled("Harmonics", Together(Drop(id::kHarmonicsType, Dropdown::kWidth,
                                             {Cycles(audio::Wave::kTriangle, 0.5f),
                                              Cycles(audio::Wave::kPulse, 0.5f),
                                              Cycles(audio::Wave::kSaw, 0.5f, true)}),
                                        Knobs({id::kHarmonics}))),
           Titled("Click", Together(Pick(id::kClickType, Picker::kWide,
                                         {Cycles(audio::Wave::kSine, 0.5f), Hiss()}),
                                    Knobs({id::kClick, id::kClickTone, id::kClickDecay}))));
    AddRow(
        Titled("Loudness", Knobs({id::kAttack, id::kHold, id::kDecay, id::kDecayCurve})),
        Across(2, Titled("Dip", Knobs({id::kDipStart, id::kDipTime, id::kDipLevel, id::kDipRise}))),
        Titled("Output", Together(Drop(id::kDriveType, Dropdown::kWidth,
                                       {Clip(DriveType::kSoft), Clip(DriveType::kHard),
                                        Clip(DriveType::kFold)}),
                                  Knobs({id::kDrive, id::kVelocity, id::kLevel}))));
    click_.sendInitialUpdate();
    dip_.sendInitialUpdate();
    Finish(window_);
  }

 private:
  static audio::Sketch CrackedMoon() {
    return
        [moon = audio::Phases({audio::kCrescent})](juce::Graphics& g, juce::Rectangle<int> area) {
          moon(g, area);
          const auto box = area.toFloat();
          juce::Path crack;
          crack.startNewSubPath(box.getRelativePoint(0.62f, 0.02f));
          for (const auto& [x, y] : {std::pair{0.5f, 0.36f}, {0.72f, 0.54f}, {0.56f, 0.98f}})
            crack.lineTo(box.getRelativePoint(x, y));
          g.strokePath(crack, juce::PathStrokeType(1.75f));
        };
  }

  // What a type of drive makes of a cycle of a sine.
  static audio::Sketch Clip(DriveType type) {
    return [type](juce::Graphics& g, juce::Rectangle<int> area) {
      const auto box = area.toFloat().withSizeKeepingCentre(3.0f * kGrid, 2.0f * kGrid);
      Patch patch;
      patch.drive_type = type;
      patch.drive_db = 8.0f;
      juce::Path path;
      for (int i = 0; i <= 64; ++i) {
        const float along = static_cast<float>(i) / 64.0f;
        const float level = Driven(patch, std::sin(juce::MathConstants<float>::twoPi * along));
        const auto point = box.getRelativePoint(along, 0.5f - level / 2.0f);
        i == 0 ? path.startNewSubPath(point) : path.lineTo(point);
      }
      g.strokePath(path, juce::PathStrokeType(audio::look::kStroke, juce::PathStrokeType::curved,
                                              juce::PathStrokeType::rounded));
    };
  }

  static audio::Sketch Hiss() {
    return [](juce::Graphics& g, juce::Rectangle<int> area) {
      const auto box = area.toFloat().withSizeKeepingCentre(3.0f * kGrid, 2.0f * kGrid);
      juce::Path path;
      const float levels[] = {0.5f, 0.1f, 0.8f, 0.3f, 1.0f, 0.0f, 0.6f, 0.25f, 0.7f, 0.5f};
      for (size_t i = 0; i < std::size(levels); ++i) {
        const auto point = box.getRelativePoint(static_cast<float>(i) / 9.0f, levels[i]);
        i == 0 ? path.startNewSubPath(point) : path.lineTo(point);
      }
      g.strokePath(path, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved,
                                              juce::PathStrokeType::rounded));
    };
  }

  Scope scope_;
  Window window_;
  juce::ParameterAttachment click_;
  juce::ParameterAttachment dip_;
};

}  // namespace

const Inks kInks{.paper = juce::Colour(0xfff4eddc),
                 .line = juce::Colour(0xffdccfb4),
                 .text = juce::Colour(0xff4a4238),
                 .trace = juce::Colour(0xffaaa3bd),
                 .click = juce::Colour(0xffe6a42c),
                 .pitch = juce::Colour(0xffc8321f),
                 .loudness = juce::Colour(0xff1f56c4)};

std::unique_ptr<juce::AudioProcessorEditor> CreateEditor(juce::AudioProcessorValueTreeState& state,
                                                         audio::Presets& presets,
                                                         const Struck& struck) {
  return std::make_unique<Editor>(state, presets, struck);
}

}  // namespace moonquake
