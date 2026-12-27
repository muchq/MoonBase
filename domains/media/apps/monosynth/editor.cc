#include "domains/media/apps/monosynth/editor.h"

#include <array>
#include <cmath>
#include <initializer_list>
#include <vector>

#include "domains/media/apps/monosynth/look.h"
#include "domains/media/apps/monosynth/parameters.h"
#include "domains/media/apps/monosynth/voice.h"

namespace monosynth {
namespace {

using look::kGrid;

constexpr int kMargin = 4 * kGrid;
constexpr int kGap = 3 * kGrid;
constexpr int kTextRow = 3 * kGrid;
constexpr int kKnob = 7 * kGrid;
constexpr int kColumn = 9 * kGrid;
constexpr int kWaveButton = 5 * kGrid;
constexpr int kControlHeight = kTextRow + kKnob + kTextRow;
constexpr int kSceneHeight = 22 * kGrid;
constexpr int kSectionHeight = kTextRow + kGrid + kControlHeight;

void DrawText(juce::Graphics& g, const juce::String& text, juce::Colour colour,
              juce::Rectangle<int> area, juce::Justification justification) {
  g.setColour(colour);
  g.setFont(look::Type());
  g.drawText(text, area, justification, false);
}

// A name, a control and its reading, stacked.
class Control : public juce::Component {
 public:
  explicit Control(juce::RangedAudioParameter& parameter) : parameter_(parameter) {}

  void paint(juce::Graphics& g) final {
    auto area = getLocalBounds();
    DrawText(g, parameter_.getName(32), look::kPaper, area.removeFromTop(kTextRow),
             juce::Justification::centred);
    DrawText(g, parameter_.getCurrentValueAsText(), look::kHaze, area.removeFromBottom(kTextRow),
             juce::Justification::centred);
  }

 protected:
  juce::Rectangle<int> Body() const { return getLocalBounds().reduced(0, kTextRow); }
  juce::RangedAudioParameter& parameter_;
};

class Knob final : public Control {
 public:
  explicit Knob(juce::RangedAudioParameter& parameter)
      : Control(parameter), attachment_(parameter, slider_) {
    slider_.setComponentID(parameter.getParameterID());
    slider_.setTitle(parameter.getName(32));
    slider_.onValueChange = [this] { repaint(); };
    addAndMakeVisible(slider_);
    setSize(kColumn, kControlHeight);
  }

  void resized() override { slider_.setBounds(Body().withSizeKeepingCentre(kKnob, kKnob)); }

 private:
  juce::Slider slider_{juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox};
  juce::SliderParameterAttachment attachment_;
};

class WaveButton final : public juce::Button {
 public:
  WaveButton(const juce::String& name, Wave wave) : Button(name), wave_(wave) {
    setComponentID(name);
    setClickingTogglesState(true);
    setRadioGroupId(1);
    setWantsKeyboardFocus(false);  // The host's keys may be playing notes.
  }

 private:
  void paintButton(juce::Graphics& g, bool highlighted, bool) override {
    constexpr int kSteps = 256;  // Enough that a jump looks vertical.
    constexpr float kCycles = 2.0f;
    const auto box = getLocalBounds().toFloat().withSizeKeepingCentre(3.0f * kGrid, 2.0f * kGrid);
    juce::Path path;
    for (int i = 0; i <= kSteps; ++i) {
      const float along = static_cast<float>(i) / kSteps;
      const float phase = std::fmod(along * kCycles, 1.0f);
      const juce::Point<float> point(
          box.getX() + along * box.getWidth(),
          box.getCentreY() - WaveShape(wave_, phase) * box.getHeight() / 2.0f);
      i == 0 ? path.startNewSubPath(point) : path.lineTo(point);
    }
    g.setColour(getToggleState() ? look::kPeach : highlighted ? look::kPaper : look::kHaze);
    g.strokePath(path, juce::PathStrokeType(look::kStroke, juce::PathStrokeType::curved,
                                            juce::PathStrokeType::rounded));
  }

  const Wave wave_;
};

class WavePicker final : public Control {
 public:
  explicit WavePicker(juce::RangedAudioParameter& parameter)
      : Control(parameter), attachment_(parameter, [this](float value) { Show(value); }) {
    setComponentID(parameter.getParameterID());
    const auto names = parameter.getAllValueStrings();
    for (int i = 0; i < names.size(); ++i) {
      auto& button =
          buttons_.emplace_back(std::make_unique<WaveButton>(names[i], static_cast<Wave>(i)));
      button->onClick = [this, i] {
        if (buttons_[static_cast<size_t>(i)]->getToggleState())
          attachment_.setValueAsCompleteGesture(static_cast<float>(i));
      };
      addAndMakeVisible(*button);
    }
    setSize(names.size() * kWaveButton, kControlHeight);
    attachment_.sendInitialUpdate();
  }

  void resized() override {
    auto area = Body();
    for (auto& button : buttons_) button->setBounds(area.removeFromLeft(kWaveButton));
  }

 private:
  void Show(float value) {
    buttons_[static_cast<size_t>(juce::roundToInt(value))]->setToggleState(
        true, juce::dontSendNotification);
    repaint();
  }

  std::vector<std::unique_ptr<WaveButton>> buttons_;
  juce::ParameterAttachment attachment_;
};

// Dusk over hills. The near hills are the filter's response from 20 Hz to
// 20 kHz, the far hills sketch one note's envelope, and the sun stands at the
// cutoff, higher with more resonance and never behind a hill. Dragging it sets
// both.
class Scene final : public juce::Component, private juce::Timer {
 public:
  explicit Scene(juce::AudioProcessorValueTreeState& state)
      : state_(state),
        cutoff_(*state.getParameter(id::kCutoff), [this](float) { repaint(); }),
        resonance_(*state.getParameter(id::kResonance), [this](float) { repaint(); }) {
    setComponentID("scene");
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
    startTimerHz(30);
  }

  bool hitTest(int x, int y) override {
    return Sun().getDistanceFrom(juce::Point<int>(x, y).toFloat()) <= kSun;
  }

  void mouseDown(const juce::MouseEvent& event) override {
    grip_ = Sun() - event.position;
    cutoff_.beginGesture();
    resonance_.beginGesture();
  }

  void mouseDrag(const juce::MouseEvent& event) override {
    const auto sun = event.position + grip_;
    const float along = juce::jlimit(0.0f, 1.0f, sun.x / static_cast<float>(getWidth()));
    const float down = sun.y / static_cast<float>(getHeight());
    cutoff_.setValueAsPartOfGesture(kLowHz * std::pow(kHighHz / kLowHz, along));
    resonance_.setValueAsPartOfGesture(juce::jlimit(0.0f, 1.0f, (kSunLow - down) / kSunClimb));
  }

  void mouseUp(const juce::MouseEvent&) override {
    cutoff_.endGesture();
    resonance_.endGesture();
  }

  void mouseDoubleClick(const juce::MouseEvent&) override {
    const Patch initial;
    cutoff_.setValueAsCompleteGesture(initial.cutoff_hz);
    resonance_.setValueAsCompleteGesture(initial.resonance);
  }

  void paint(juce::Graphics& g) override {
    drawn_ = ReadPatch(state_);
    const auto area = getLocalBounds().toFloat();

    juce::ColourGradient sky(look::kNight, 0.0f, 0.0f, look::kPlum, 0.0f, area.getBottom(), false);
    sky.addColour(0.45, look::kDusk);
    g.setGradientFill(sky);
    g.fillRect(area);

    g.setColour(look::kPeach);
    g.fillEllipse(juce::Rectangle<float>(2.0f * kSun, 2.0f * kSun).withCentre(Sun()));

    g.setColour(look::kHill);
    g.fillPath(FarHills());
    g.setColour(look::kNight);  // The ground the controls stand on.
    g.fillPath(NearHills());
  }

 private:
  static constexpr float kLowHz = 20.0f;
  static constexpr float kHighHz = 20000.0f;
  static constexpr float kSun = 3.0f * kGrid;  // Its radius.
  // Where the sun stands without resonance, and how far full resonance lifts
  // it, as parts of the height.
  static constexpr float kSunLow = 0.4f;
  static constexpr float kSunClimb = 0.25f;

  void timerCallback() override {
    if (ReadPatch(state_) != drawn_) repaint();
  }

  juce::Point<float> Sun() const {
    const Patch patch = ReadPatch(state_);
    return {static_cast<float>(getWidth()) * std::log(patch.cutoff_hz / kLowHz) /
                std::log(kHighHz / kLowHz),
            static_cast<float>(getHeight()) * (kSunLow - kSunClimb * patch.resonance)};
  }

  // Closes a skyline, given as heights from 0 to 1, down to the ground.
  template <typename Height>
  juce::Path Hills(Height height) const {
    const auto width = static_cast<float>(getWidth());
    const auto ground = static_cast<float>(getHeight());
    juce::Path path;
    path.startNewSubPath(0.0f, ground);
    for (float x = 0.0f; x <= width; x += 2.0f) path.lineTo(x, ground * (1.0f - height(x / width)));
    path.lineTo(width, ground);
    path.closeSubPath();
    return path;
  }

  juce::Path NearHills() const {
    return Hills([this](float x) {
      const float hz = kLowHz * std::pow(kHighHz / kLowHz, x);
      const float db = juce::Decibels::gainToDecibels(
          LowPass::Magnitude(hz, drawn_.cutoff_hz, drawn_.resonance), -60.0f);
      return juce::jmap(juce::jlimit(-36.0f, 20.0f, db), -36.0f, 20.0f, 0.02f, 0.5f);
    });
  }

  juce::Path FarHills() const {
    // Square roots let a 5 ms attack and a 5 s release share the picture.
    const float attack = std::sqrt(drawn_.attack_s) + 0.1f;
    const float decay = std::sqrt(drawn_.decay_s) + 0.1f;
    const float release = std::sqrt(drawn_.release_s) + 0.1f;
    constexpr float kHold = 0.8f;
    const float total = attack + decay + kHold + release;
    return Hills([=, this](float x) {
      const auto ease = [](float t) { return t * t * (3.0f - 2.0f * t); };
      float t = x * total;
      float level = 0.0f;
      if (t < attack) {
        level = ease(t / attack);
      } else if ((t -= attack) < decay) {
        level = juce::jmap(ease(t / decay), 1.0f, drawn_.sustain);
      } else if ((t -= decay) < kHold) {
        level = drawn_.sustain;
      } else if ((t -= kHold) < release) {
        level = drawn_.sustain * (1.0f - ease(t / release));
      }
      return 0.12f + 0.42f * level;
    });
  }

  const juce::AudioProcessorValueTreeState& state_;
  juce::ParameterAttachment cutoff_;
  juce::ParameterAttachment resonance_;
  juce::Point<float> grip_;  // From where the mouse holds the sun to its centre.
  Patch drawn_;
};

// A titled group of controls under a hairline.
class Section final : public juce::Component {
 public:
  Section(const juce::String& title, std::vector<std::unique_ptr<Control>> controls)
      : title_(title), controls_(std::move(controls)) {
    int width = 0;
    for (auto& control : controls_) {
      addAndMakeVisible(*control);
      control->setTopLeftPosition(width, kSectionHeight - kControlHeight);
      width += control->getWidth();
    }
    setSize(width, kSectionHeight);
  }

  void paint(juce::Graphics& g) override {
    g.setColour(look::kLine);
    g.fillRect(getLocalBounds().removeFromTop(1));
    DrawText(g, title_, look::kHaze, getLocalBounds().removeFromTop(kTextRow + kGrid),
             juce::Justification::centredLeft);
  }

 private:
  const juce::String title_;
  const std::vector<std::unique_ptr<Control>> controls_;
};

class Editor final : public juce::AudioProcessorEditor {
 public:
  Editor(juce::AudioProcessor& processor, juce::AudioProcessorValueTreeState& state)
      : AudioProcessorEditor(processor), scene_(state) {
    setLookAndFeel(&look_);
    addAndMakeVisible(scene_);

    const auto knobs = [&](std::initializer_list<const char*> ids) {
      std::vector<std::unique_ptr<Control>> controls;
      for (const char* id : ids)
        controls.push_back(std::make_unique<Knob>(*state.getParameter(id)));
      return controls;
    };
    auto oscillator = knobs({id::kGlide});
    oscillator.insert(oscillator.begin(),
                      std::make_unique<WavePicker>(*state.getParameter(id::kWave)));
    sections_[0] = std::make_unique<Section>("Oscillator", std::move(oscillator));
    sections_[1] =
        std::make_unique<Section>("Filter", knobs({id::kCutoff, id::kResonance, id::kSweep}));
    sections_[2] = std::make_unique<Section>(
        "Envelope", knobs({id::kAttack, id::kDecay, id::kSustain, id::kRelease}));
    sections_[3] = std::make_unique<Section>("Output", knobs({id::kLevel}));

    int x = kMargin;
    for (auto& section : sections_) {
      addAndMakeVisible(*section);
      section->setTopLeftPosition(x, kSceneHeight + kGap);
      x += section->getWidth() + kGap;
    }
    setSize(x - kGap + kMargin, kSceneHeight + kGap + kSectionHeight + kGap);
  }

  ~Editor() override { setLookAndFeel(nullptr); }

  void paint(juce::Graphics& g) override { g.fillAll(look::kNight); }
  void resized() override { scene_.setBounds(getLocalBounds().removeFromTop(kSceneHeight)); }

 private:
  look::LookAndFeel look_;
  Scene scene_;
  std::array<std::unique_ptr<Section>, 4> sections_;
};

}  // namespace

std::unique_ptr<juce::AudioProcessorEditor> CreateEditor(
    juce::AudioProcessor& processor, juce::AudioProcessorValueTreeState& state) {
  return std::make_unique<Editor>(processor, state);
}

}  // namespace monosynth
