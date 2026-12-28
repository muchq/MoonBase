#include "domains/media/apps/moonroof/editor.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

#include "domains/media/apps/moonroof/parameters.h"
#include "domains/media/libs/audio/ui/editor.h"
#include "domains/media/libs/audio/ui/space.h"

namespace moonroof {
namespace {

using audio::look::kGrid;

constexpr float kFloorDb = -36.0f;  // The bottom of the window, for the level.

float ReductionDb(const Meter::Moment& moment) {
  return -juce::Decibels::gainToDecibels(moment.gain);
}

// The last few seconds, newest on the right. Mist from below is the level that comes
// out. What hangs from the top is how much the limiter turned down, to the same scale.
class Window final : public juce::Component, public juce::Timer {
 public:
  Window(const Meter& meter, const audio::Space& space) : meter_(meter), space_(space) {
    setComponentID("scene");
    setInterceptsMouseClicks(false, false);
    const auto& theme = space_.nebula.theme();
    reading_.setComponentID("reading");
    reading_.setFont(audio::look::Type());
    reading_.setColour(juce::Label::textColourId, theme.ink);
    reading_.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(reading_);
    Show();
    startTimerHz(30);
  }

  void timerCallback() override {
    const auto moments = meter_.Read();
    if (moments == moments_) return;
    moments_ = moments;
    Show();
    repaint();
  }

  void resized() override {
    reading_.setBounds(
        getLocalBounds().reduced(2 * kGrid).removeFromBottom(3 * kGrid).removeFromLeft(12 * kGrid));
  }

  void paint(juce::Graphics& g) override {
    g.setColour(space_.mist);
    g.fillPath(Bank(1.0f, [](const Meter::Moment& moment) {
      return 1.0f - juce::Decibels::gainToDecibels(moment.level, kFloorDb) / kFloorDb;
    }));
    g.setColour(space_.envelope);
    g.fillPath(Bank(0.0f, [](const Meter::Moment& moment) {
      return std::min(ReductionDb(moment) / -kFloorDb, 1.0f);
    }));
    audio::look::Place(g, space_.nebula.Glass(), getLocalBounds());
    g.setColour(space_.nebula.theme().menu);
    g.fillRoundedRectangle(reading_.getBounds().toFloat(), 1.5f * kGrid);
  }

 private:
  static constexpr auto kSecond = static_cast<size_t>(1.0f / Meter::kMoment);

  // The most in the last second, to have time to read it.
  void Show() {
    float most = 0.0f;
    for (size_t i = moments_.size() - kSecond; i < moments_.size(); ++i)
      most = std::max(most, ReductionDb(moments_[i]));
    reading_.setText(juce::String(most, 1) + " dB down", juce::dontSendNotification);
  }

  // From an edge of the window, 0 at the top and 1 at the bottom, to as far across it
  // as `reach` says.
  juce::Path Bank(float edge, auto reach) const {
    const auto width = static_cast<float>(getWidth()), height = static_cast<float>(getHeight());
    const float across = edge == 0.0f ? height : -height;
    juce::Path bank;
    bank.startNewSubPath(0.0f, edge * height);
    for (size_t i = 0; i < moments_.size(); ++i)
      bank.lineTo(width * static_cast<float>(i) / static_cast<float>(moments_.size() - 1),
                  edge * height + across * reach(moments_[i]));
    bank.lineTo(width, edge * height);
    bank.closeSubPath();
    return bank;
  }

  const Meter& meter_;
  const audio::Space& space_;
  Meter::Moments moments_ = meter_.Read();
  juce::Label reading_;
};

// Here first, for the base below to draw with.
struct HoldsArt {
  const juce::SharedResourcePointer<audio::NightSpace> art_;
};

class Editor final : private HoldsArt, public audio::Editor {
 public:
  Editor(juce::AudioProcessorValueTreeState& state, audio::Presets& presets, const Meter& meter)
      : audio::Editor({
            .state = state,
            .presets = presets,
            .backdrop = art_->nebula,
            .window_height = 24 * kGrid,
            .sources = {},
            .routes = {},
        }),
        window_(meter, *art_),
        mode_(*state.getParameter(id::kMode), [this](float mode) {
          KnobFor(id::kRelease).SetUnused(juce::roundToInt(mode) == 0 ? "Auto" : "");
        }) {
    auto release = Knobs({id::kRelease});
    release.insert(release.begin(),
                   Pick(id::kMode, 8 * kGrid, {audio::Words("Auto"), audio::Words("Manual")}));
    AddRow(Titled("Limit", Knobs({id::kThreshold, id::kCeiling})),
           Titled("Release", std::move(release)));
    mode_.sendInitialUpdate();
    Finish(window_);
  }

 private:
  Window window_;
  juce::ParameterAttachment mode_;
};

}  // namespace

std::unique_ptr<juce::AudioProcessorEditor> CreateEditor(juce::AudioProcessorValueTreeState& state,
                                                         audio::Presets& presets,
                                                         const Meter& meter) {
  return std::make_unique<Editor>(state, presets, meter);
}

}  // namespace moonroof
