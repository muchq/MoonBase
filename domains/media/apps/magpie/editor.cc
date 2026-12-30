#include "domains/media/apps/magpie/editor.h"

#include <utility>
#include <vector>

#include "domains/media/apps/magpie/bird.h"
#include "domains/media/apps/magpie/patch.h"
#include "domains/media/apps/magpie/scene.h"
#include "domains/media/libs/audio/dsp/song.h"
#include "domains/media/libs/audio/ui/editor.h"
#include "domains/media/libs/audio/ui/space.h"

namespace magpie {
namespace {

using audio::Dropdown;
using audio::Picker;
using audio::Response;
using audio::SourceView;
using audio::Words;
using audio::look::kGrid;

constexpr char kPlayable[] = "*.wav;*.aif;*.aiff;*.aifc";

// Here first, for the base below to draw with.
struct HoldsArt {
  const juce::SharedResourcePointer<audio::NightSpace> art_;
};

audio::Sketch Mark() {
  return [](juce::Graphics& g, juce::Rectangle<int> area) {
    const auto box = area.toFloat();
    auto bird = BirdPath();
    g.fillPath(bird, bird.getTransformToScaleToFit(box, true));
  };
}

void DrawFolder(juce::Graphics& g, juce::Rectangle<int> area) {
  const auto box = area.toFloat().withSizeKeepingCentre(15.0f, 11.0f);
  juce::Path folder;
  folder.addRoundedRectangle(box.withTrimmedTop(2.0f), 1.5f);
  folder.addRoundedRectangle(box.withSize(7.0f, 5.0f), 1.5f);
  g.fillPath(folder);
}

void DrawCross(juce::Graphics& g, juce::Rectangle<int> area) {
  const auto box = area.toFloat().withSizeKeepingCentre(9.0f, 9.0f);
  g.drawLine({box.getTopLeft(), box.getBottomRight()}, 2.0f);
  g.drawLine({box.getBottomLeft(), box.getTopRight()}, 2.0f);
}

class Editor final : private HoldsArt, public audio::Editor, public juce::FileDragAndDropTarget {
 public:
  Editor(juce::AudioProcessorValueTreeState& state, audio::Presets& presets, Deck& deck)
      : audio::Editor({
            .state = state,
            .presets = presets,
            .backdrop = art_->nebula,
            .window_height = 24 * kGrid,
            .invitation = juce::String("Drop a sound here to play it") +
                          juce::String(juce::CharPointer_UTF8(" \u00b7 ")),
            // In the order of kSources.
            .sources = {{kEnvelope.name, art_->envelope, art_->envelope_text,
                         SourceView::Mark::kPeak, false},
                        {kVelocity.name, art_->velocity, art_->velocity, SourceView::Mark::kStar,
                         false},
                        {kWheel.name, art_->wheel, art_->wheel, SourceView::Mark::kSquare, false}},
            .routes = audio::ViewsOf<kRoutes>(
                [](const Route& route) { return route.depth == &Depths::cutoff_octaves; }),
            .mark = Mark(),
            .poster = AboutPoster(art_->lfo, audio::look::kNight.name),
        }),
        state_(state),
        deck_(deck),
        scene_(state, deck, art_->nebula, art_->lfo),
        loop_(*state.getParameter(id::kLoop),
              [this](float loop) {
                KnobFor(id::kLoopStart).SetUnused(loop >= 0.5f ? "" : "Loop off");
              }),
        sync_(*state.getParameter(id::kEchoSync), [this](float note) {
          KnobFor(id::kEchoTime).SetUnused(note >= 0.5f ? "Synced" : "");
        }) {
    scene_.on_hint = [this](const juce::String& text) { Hint(text); };
    auto sample =
        Titled("Sample", Together(Knobs({id::kTune}), Knobs({id::kStart, id::kEnd}, audio::kNarrow),
                                  Pick(id::kLoop, Picker::kNumber, {Words("Off"), Words("On")}),
                                  Knobs({id::kLoopStart}, audio::kNarrow)));
    std::vector<std::unique_ptr<audio::Key>> keys;
    keys.push_back(std::make_unique<audio::Key>("open", "Open a sound file", DrawFolder,
                                                [this] { Choose(); }));
    keys.push_back(std::make_unique<audio::Key>("eject", "Go back to the built-in sound", DrawCross,
                                                [this] { Eject(); }));
    sample->AddKeys(std::move(keys));

    std::vector<audio::Sketch> lengths{Words("Off")};
    for (const auto& length : audio::kEchoLengths) lengths.push_back(Words(length.label));
    // The sound's path, and what moves it on the way.
    AddRow(Across(2, std::move(sample)),
           Titled("Filter",
                  Together(Drop(id::kFilterType, Dropdown::kWidth,
                                {Response(FilterType::kLowPass), Response(FilterType::kHighPass),
                                 Response(FilterType::kBandPass), Response(FilterType::kNotch)}),
                           Knobs({id::kCutoff, id::kResonance}),
                           Knobs({id::kDrive}, audio::kNarrow))));
    AddRow(Moving(kEnvelope.index,
                  Knobs({id::kAttack, id::kDecay, id::kSustain, id::kRelease}, audio::kNarrow)),
           Handles("Play", {kVelocity.index, kWheel.index}),
           Titled("Output", Together(Knobs({id::kLevel}), Knobs({id::kVelocity}, audio::kNarrow))));
    AddRow(Titled("Echo", Together(Knobs({id::kEcho}, audio::kNarrow),
                                   Drop(id::kEchoSync, 10 * kGrid, std::move(lengths)),
                                   Knobs({id::kEchoTime, id::kEchoFeedback}, audio::kNarrow))),
           Across(2, Titled("Reverb", Knobs({id::kReverb, id::kReverbSize, id::kReverbDecay},
                                            audio::kNarrow))));
    loop_.sendInitialUpdate();
    sync_.sendInitialUpdate();
    Finish(scene_);
  }

 private:
  bool isInterestedInFileDrag(const juce::StringArray& files) override { return files.size() == 1; }
  void fileDragEnter(const juce::StringArray&, int, int) override { scene_.Offer(true); }
  void fileDragExit(const juce::StringArray&) override { scene_.Offer(false); }
  void filesDropped(const juce::StringArray& files, int, int) override {
    scene_.Offer(false);
    Load(juce::File(files[0]));
  }

  void Load(const juce::File& file) {
    const auto problem = deck_.Load(file);
    scene_.Say(problem);
    if (problem.isEmpty()) Untrim();
  }
  void Eject() {
    deck_.Eject();
    scene_.Say({});
    Untrim();
  }
  // What was right for the last recording means nothing in the next.
  void Untrim() {
    for (const char* id : kOfTheRecording) {
      auto& parameter = *state_.getParameter(id);
      parameter.beginChangeGesture();
      parameter.setValueNotifyingHost(parameter.getDefaultValue());
      parameter.endChangeGesture();
    }
  }

  void Choose() {
    chooser_ = std::make_unique<juce::FileChooser>("Open a sound", juce::File(), kPlayable);
    chooser_->launchAsync(
        juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [this](const juce::FileChooser& chosen) {
          if (const auto file = chosen.getResult(); file != juce::File()) Load(file);
        });
  }

  juce::AudioProcessorValueTreeState& state_;
  Deck& deck_;
  Scene scene_;
  juce::ParameterAttachment loop_, sync_;
  std::unique_ptr<juce::FileChooser> chooser_;  // Closing the editor closes it.
};

}  // namespace

std::unique_ptr<juce::AudioProcessorEditor> CreateEditor(juce::AudioProcessorValueTreeState& state,
                                                         audio::Presets& presets, Deck& deck) {
  return std::make_unique<Editor>(state, presets, deck);
}

}  // namespace magpie
