#include "domains/media/apps/moono/editor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "domains/media/apps/moono/look.h"
#include "domains/media/apps/moono/parameters.h"
#include "domains/media/apps/moono/voice.h"

namespace moono {
namespace {

using look::kGrid;

constexpr int kMargin = 2 * kGrid;
constexpr int kPad = kGrid;  // Inside a card.
constexpr int kTextRow = 3 * kGrid;
constexpr int kKnob = 7 * kGrid;
constexpr int kDepth = 2 * kGrid;
constexpr int kColumn = kDepth + kKnob + kDepth;
constexpr int kWaveButton = 5 * kGrid;
constexpr int kControlHeight = kTextRow + kKnob + kTextRow;
constexpr int kSceneHeight = 24 * kGrid;
constexpr int kSectionHeight = kPad + kTextRow + kControlHeight + kPad;

juce::Colour ColourOf(const Source& source) {
  return source.index == kLfo.index ? look::kLfoColour : look::kEnvelopeColour;
}

// A source's mark, in colour and shape: the LFO is round like its moon, the
// envelope is a peak.
void DrawMark(juce::Graphics& g, const Source& source, juce::Point<float> centre, bool filled) {
  const auto box = juce::Rectangle<float>(kGrid, kGrid).withCentre(centre);
  juce::Path mark;
  if (source.index == kLfo.index) {
    mark.addEllipse(box);
  } else {
    mark.addTriangle(box.getBottomLeft(), {box.getCentreX(), box.getY()}, box.getBottomRight());
  }
  if (filled) {
    g.fillPath(mark);
  } else {
    g.strokePath(mark, juce::PathStrokeType(1.0f));
  }
}

juce::String Utf8(const char* text) { return juce::CharPointer_UTF8(text); }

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
    DrawText(g, parameter_.getName(32), look::kInk, area.removeFromTop(kTextRow),
             juce::Justification::centred);
    DrawReading(g, area.removeFromBottom(kTextRow));
  }

 protected:
  virtual void DrawReading(juce::Graphics& g, juce::Rectangle<int> area) {
    DrawText(g, parameter_.getCurrentValueAsText(), look::kMuted, area,
             juce::Justification::centred);
  }

  juce::Rectangle<int> Body() const { return getLocalBounds().reduced(0, kTextRow); }
  juce::RangedAudioParameter& parameter_;
};

constexpr float kUnusedAlpha = 0.4f;  // Of a control the sound does not use.

// How far one source moves one control: a small mark to drag up or down, with
// room above it that takes the mouse too.
class DepthDial final : public juce::Slider {
 public:
  DepthDial(const Source& source, const Route& route, juce::RangedAudioParameter& parameter)
      : Slider(RotaryVerticalDrag, NoTextBox),
        source_(source),
        route_(route),
        parameter_(parameter),
        attachment_(parameter, *this) {
    setComponentID(parameter.getParameterID());
    setTitle(parameter.getName(32));
    setDoubleClickReturnValue(true, 0.0);  // Unroutes it.
  }

  // Underlined, as with a minus sign, when it moves the other way.
  void paint(juce::Graphics& g) override {
    const bool routed = depth() != 0.0f;
    const auto centre =
        getLocalBounds().toFloat().removeFromBottom(static_cast<float>(kDepth)).getCentre();
    g.setColour(routed || isMouseOverOrDragging() ? colour_ : look::kMuted);
    DrawMark(g, source_, centre, routed);
    if (depth() < 0.0f)
      g.fillRect(juce::Rectangle<float>(static_cast<float>(kDepth), 2.0f)
                     .withCentre(centre.translated(0.0f, 0.75f * kGrid)));
  }

  juce::String Hint() const {
    const juce::String route = source_.name + Utf8(" \u2192 ") + route_.name;
    if (depth() == 0.0f) return route + Utf8(" \u00b7 drag \u2195 to connect");
    return route + Utf8(" \u00b7 ") + parameter_.getCurrentValueAsText() +
           Utf8(" \u00b7 drag \u2195 \u00b7 double-click to remove");
  }

  void SetInUse(bool in_use) {
    colour_ = in_use ? ColourOf(source_) : look::kMuted;
    setAlpha(in_use ? 1.0f : kUnusedAlpha);
  }

  float depth() const { return static_cast<float>(getValue()); }
  const Source& source() const { return source_; }
  juce::RangedAudioParameter& parameter() const { return parameter_; }

 private:
  const Source source_;
  const Route route_;
  juce::Colour colour_ = ColourOf(source_);
  juce::RangedAudioParameter& parameter_;
  juce::SliderParameterAttachment attachment_;
};

class Knob final : public Control {
 public:
  // Called with what to tell the player, and with nothing once that is over.
  std::function<void(const juce::String&)> on_hint = [](const juce::String&) {};

  Knob(juce::AudioProcessorValueTreeState& state, const char* id)
      : Control(*state.getParameter(id)),
        attachment_(parameter_, slider_),
        wave_(*state.getParameter(id::kWave), [this](float wave) { ShowUse(wave); }) {
    slider_.setComponentID(id);
    slider_.setTitle(parameter_.getName(32));
    slider_.onValueChange = [this] { repaint(); };
    slider_.addMouseListener(this, false);
    addAndMakeVisible(slider_);
    for (const Route& route : kRoutes) {
      if (juce::String(route.id) != id) continue;
      route_ = &route;
      for (const Source& source : kSources) {
        auto& dial = depths_[source.index];
        dial = std::make_unique<DepthDial>(source, route,
                                           *state.getParameter(route.ids[source.index]));
        dial->onValueChange = [this, shown = dial.get()] {
          if (shown->isMouseOverOrDragging()) on_hint(shown->Hint());
          repaint();
        };
        dial->addMouseListener(this, false);
        addAndMakeVisible(*dial);
      }
    }
    setSize(kColumn, kControlHeight);
    wave_.sendInitialUpdate();
  }

  bool routable() const { return route_ != nullptr; }

  // Starts a source moving this control, unless it already does.
  void Connect(const Source& source) {
    const auto& dial = *depths_[source.index];
    if (dial.depth() == 0.0f) {
      auto& depth = dial.parameter();
      depth.beginChangeGesture();
      depth.setValueNotifyingHost(depth.convertTo0to1(route_->starts[source.index]));
      depth.endChangeGesture();
    }
    on_hint(dial.Hint());
  }

  // Lights the ring as somewhere `source` can go, brighter once it is `over`
  // it. Null puts it out.
  void Offer(const Source* source, bool over = false) {
    offered_ = source == nullptr ? std::nullopt
                                 : std::optional(ColourOf(*source).withAlpha(over ? 1.0f : 0.4f));
    repaint();
  }

  void resized() override {
    auto body = Body();
    for (size_t i = 0; i < depths_.size(); ++i)
      if (depths_[i] != nullptr)
        depths_[i]->setBounds(i == 0 ? body.removeFromLeft(kDepth) : body.removeFromRight(kDepth));
    slider_.setBounds(Body().withSizeKeepingCentre(kKnob, kKnob));
  }

  // The range each source covers, on rings inside the knob's own.
  void paintOverChildren(juce::Graphics& g) override {
    const auto dial = slider_.getBounds().toFloat();
    const auto travel = slider_.getRotaryParameters();
    if (offered_) look::DrawArc(g, dial, 0, travel, 0.0f, 1.0f, *offered_);
    for (const auto& depth : depths_) {
      if (depth == nullptr || depth->depth() == 0.0f) continue;
      const bool both_ways = depth->source().index == kLfo.index;
      const float a = both_ways ? Position(-depth->depth()) : Position(0.0f);
      const float b = Position(depth->depth());
      look::DrawArc(g, dial, static_cast<int>(depth->source().index) + 1, travel, std::min(a, b),
                    std::max(a, b),
                    unused_ ? look::kMuted.withAlpha(kUnusedAlpha) : ColourOf(depth->source()));
    }
  }

 private:
  void DrawReading(juce::Graphics& g, juce::Rectangle<int> area) override {
    for (const auto& depth : depths_)
      if (depth != nullptr && depth->isMouseOverOrDragging())
        return DrawText(g, depth->parameter().getCurrentValueAsText(), ColourOf(depth->source()),
                        area, juce::Justification::centred);
    if (unused_ && !slider_.isMouseOverOrDragging())
      return DrawText(g, "Pulse only", look::kMuted, area, juce::Justification::centred);
    Control::DrawReading(g, area);
  }

  // Only a pulse has a width. The control still works, for setting it first.
  void ShowUse(float wave) {
    unused_ = parameter_.getParameterID() == id::kWidth &&
              static_cast<Wave>(juce::roundToInt(wave)) != Wave::kPulse;
    slider_.setAlpha(unused_ ? kUnusedAlpha : 1.0f);
    slider_.setColour(juce::Slider::rotarySliderFillColourId, unused_ ? look::kMuted : look::kBlue);
    for (auto& depth : depths_)
      if (depth != nullptr) depth->SetInUse(!unused_);
    repaint();
  }

  // From the knob and its marks.
  void mouseEnter(const juce::MouseEvent& event) override {
    if (const auto* dial = dynamic_cast<DepthDial*>(event.eventComponent)) on_hint(dial->Hint());
    repaint();
  }
  void mouseExit(const juce::MouseEvent& event) override {
    if (dynamic_cast<DepthDial*>(event.eventComponent) != nullptr) on_hint({});
    repaint();
  }
  void mouseUp(const juce::MouseEvent&) override { repaint(); }

  // Where on the knob's travel its value lands when moved by `depth`.
  float Position(float depth) const {
    const auto value = static_cast<float>(slider_.getValue());
    const bool octaves = route_->depth == &Depths::cutoff_octaves;
    const auto& range = parameter_.getNormalisableRange();
    return range.convertTo0to1(
        juce::jlimit(range.start, range.end, octaves ? value * std::exp2(depth) : value + depth));
  }

  juce::Slider slider_{juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox};
  juce::SliderParameterAttachment attachment_;
  const Route* route_ = nullptr;
  std::array<std::unique_ptr<DepthDial>, kSources.size()> depths_;
  std::optional<juce::Colour> offered_;
  bool unused_ = false;
  juce::ParameterAttachment wave_;
};

// A source's name, to drag onto the knobs it should move.
class SourceHandle final : public juce::Component {
 public:
  // Called as it moves over the editor, and once more when let go.
  std::function<void(const Source&, const juce::MouseEvent&, bool dropped)> on_drag;
  std::function<void(const Source&, bool over)> on_hover;

  explicit SourceHandle(const Source& source) : source_(source) {
    setComponentID(juce::String(source.name) + " source");
    setTitle(source.name);
    setMouseCursor(juce::MouseCursor::DraggingHandCursor);
  }

  void paint(juce::Graphics& g) override {
    g.setColour(ColourOf(source_));
    g.fillRoundedRectangle(getLocalBounds().toFloat().reduced(0.0f, 1.0f), 1.5f * kGrid);
    g.setColour(look::kCap);
    DrawMark(g, source_, {1.5f * kGrid, static_cast<float>(getHeight()) / 2.0f}, true);
    DrawText(g, source_.name, look::kCap, getLocalBounds().withTrimmedLeft(5 * kGrid / 2),
             juce::Justification::centredLeft);
  }

  void mouseEnter(const juce::MouseEvent&) override { on_hover(source_, true); }
  void mouseExit(const juce::MouseEvent&) override { on_hover(source_, false); }
  void mouseDrag(const juce::MouseEvent& event) override { on_drag(source_, event, false); }
  void mouseUp(const juce::MouseEvent& event) override { on_drag(source_, event, true); }

 private:
  const Source source_;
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
          box.getCentreY() - WaveShape(wave_, phase, 0.7f) * box.getHeight() / 2.0f);
      i == 0 ? path.startNewSubPath(point) : path.lineTo(point);
    }
    g.setColour(getToggleState() ? look::kBlue : highlighted ? look::kInk : look::kMuted);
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

// The sky. The mist along the bottom is the filter's response from 20 Hz to
// 20 kHz, and the fainter bank behind it sketches one note's envelope. The
// planet stands at the cutoff, higher with more resonance, and dragging it sets
// both. Its moon goes round once for each cycle of the LFO.
class Scene final : public juce::Component, private juce::Timer {
 public:
  Scene(juce::AudioProcessorValueTreeState& state, const std::atomic<float>& lfo_phase)
      : state_(state),
        lfo_phase_(lfo_phase),
        cutoff_(*state.getParameter(id::kCutoff), [this](float) { repaint(); }),
        resonance_(*state.getParameter(id::kResonance), [this](float) { repaint(); }) {
    setComponentID("scene");
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
    startTimerHz(30);
  }

  bool hitTest(int x, int y) override {
    return Planet().getDistanceFrom(juce::Point<int>(x, y).toFloat()) <= kPlanet;
  }

  void mouseDown(const juce::MouseEvent& event) override {
    grip_ = Planet() - event.position;
    cutoff_.beginGesture();
    resonance_.beginGesture();
  }

  void mouseDrag(const juce::MouseEvent& event) override {
    const auto planet = event.position + grip_;
    const float along = juce::jlimit(0.0f, 1.0f, planet.x / static_cast<float>(getWidth()));
    const float down = planet.y / static_cast<float>(getHeight());
    cutoff_.setValueAsPartOfGesture(kLowHz * std::pow(kHighHz / kLowHz, along));
    resonance_.setValueAsPartOfGesture(
        juce::jlimit(0.0f, 1.0f, (kPlanetLow - down) / kPlanetClimb));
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
    drawn_phase_ = lfo_phase_;
    g.setColour(look::kVeil);
    g.fillPath(EnvelopeBank());
    {
      const juce::Graphics::ScopedSaveState saved(g);
      g.addTransform(
          juce::AffineTransform::rotation(juce::degreesToRadians(-24.0f)).translated(Planet()));
      // The moon's orbit lies along the rings, as in TippyCasts.
      const float angle = juce::MathConstants<float>::twoPi * drawn_phase_;
      const juce::Point<float> moon(2.65f * kPlanet * std::cos(angle),
                                    2.65f * 0.29f * kPlanet * std::sin(angle));
      const bool in_front = moon.y >= 0.0f;
      if (!in_front) DrawMoon(g, moon);
      g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
      g.setOpacity(1.0f);  // Not the last colour's.
      g.drawImage(planet_, juce::Rectangle<float>(4.5f * kPlanet, 2.25f * kPlanet).withCentre({}));
      if (in_front) DrawMoon(g, moon);
    }
    g.setColour(look::kMist);
    g.fillPath(FilterMist());
  }

 private:
  static constexpr float kLowHz = 20.0f;
  static constexpr float kHighHz = 20000.0f;
  static constexpr float kPlanet = 3.0f * kGrid;  // Its radius, without the rings.
  // Where the planet stands without resonance, and how far full resonance lifts
  // it, as parts of the height.
  static constexpr float kPlanetLow = 0.4f;
  static constexpr float kPlanetClimb = 0.2f;

  void timerCallback() override {
    if (ReadPatch(state_) != drawn_ || lfo_phase_ != drawn_phase_) repaint();
  }

  static void DrawMoon(juce::Graphics& g, juce::Point<float> centre) {
    constexpr float kRadius = 0.16f * kPlanet;
    const auto light = centre + juce::Point<float>(-0.65f, -0.36f) * kRadius;
    juce::ColourGradient shade(juce::Colours::white, light, look::kLfoColour,
                               light.translated(1.45f * kRadius, 0.0f), true);
    shade.addColour(0.35, juce::Colours::cyan);
    g.setGradientFill(shade);
    g.fillEllipse(juce::Rectangle<float>(2.0f * kRadius, 2.0f * kRadius).withCentre(centre));
  }

  juce::Point<float> Planet() const {
    const Patch patch = ReadPatch(state_);
    return {static_cast<float>(getWidth()) * std::log(patch.cutoff_hz / kLowHz) /
                std::log(kHighHz / kLowHz),
            static_cast<float>(getHeight()) * (kPlanetLow - kPlanetClimb * patch.resonance)};
  }

  // Closes an outline, given as heights from 0 to 1, down to the ground.
  template <typename Height>
  juce::Path Bank(Height height) const {
    const auto width = static_cast<float>(getWidth());
    const auto ground = static_cast<float>(getHeight());
    juce::Path path;
    path.startNewSubPath(0.0f, ground);
    for (float x = 0.0f; x <= width; x += 2.0f) path.lineTo(x, ground * (1.0f - height(x / width)));
    path.lineTo(width, ground);
    path.closeSubPath();
    return path;
  }

  juce::Path FilterMist() const {
    return Bank([this](float x) {
      const float hz = kLowHz * std::pow(kHighHz / kLowHz, x);
      const float db = juce::Decibels::gainToDecibels(
          LowPass::Magnitude(hz, drawn_.cutoff_hz, drawn_.resonance), -60.0f);
      return juce::jmap(juce::jlimit(-36.0f, 20.0f, db), -36.0f, 20.0f, 0.02f, 0.5f);
    });
  }

  juce::Path EnvelopeBank() const {
    // Square roots let a 5 ms attack and a 5 s release share the picture.
    const float attack = std::sqrt(drawn_.attack_s) + 0.1f;
    const float decay = std::sqrt(drawn_.decay_s) + 0.1f;
    const float release = std::sqrt(drawn_.release_s) + 0.1f;
    constexpr float kHold = 0.8f;
    const float total = attack + decay + kHold + release;
    return Bank([=, this](float x) {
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
  const std::atomic<float>& lfo_phase_;
  juce::ParameterAttachment cutoff_;
  juce::ParameterAttachment resonance_;
  juce::Point<float> grip_;  // From where the mouse holds the planet to its centre.
  Patch drawn_;
  float drawn_phase_ = 0.0f;
  // Halved once, since drawing it at a tenth of its size would skip pixels.
  const juce::SharedResourcePointer<look::Art> art_;
  const juce::Image planet_ =
      art_->planet.rescaled(art_->planet.getWidth() / 2, art_->planet.getHeight() / 2,
                            juce::Graphics::highResamplingQuality);
};

// A card of controls, under a title or the handle of the source they shape.
class Section final : public juce::Component {
 public:
  Section(const juce::String& title, std::unique_ptr<juce::Component> handle,
          std::vector<std::unique_ptr<Control>> controls)
      : title_(title), handle_(std::move(handle)), controls_(std::move(controls)) {
    int x = kPad;
    for (auto& control : controls_) {
      addAndMakeVisible(*control);
      control->setTopLeftPosition(x, kPad + kTextRow);
      x += control->getWidth();
    }
    setSize(x + kPad, kSectionHeight);
    if (handle_ != nullptr) {
      addAndMakeVisible(*handle_);
      handle_->setBounds(kPad, kPad, kColumn, kTextRow);
    }
  }

  void paint(juce::Graphics& g) override {
    g.setColour(look::kCard);
    g.fillRoundedRectangle(getLocalBounds().toFloat(), 2.0f * kGrid);
    if (handle_ == nullptr)
      DrawText(g, title_, look::kMuted,
               getLocalBounds().reduced(2 * kPad, kPad).removeFromTop(kTextRow),
               juce::Justification::centredLeft);
  }

 private:
  const juce::String title_;
  const std::unique_ptr<juce::Component> handle_;
  const std::vector<std::unique_ptr<Control>> controls_;
};

class Editor final : public juce::AudioProcessorEditor {
 public:
  Editor(juce::AudioProcessor& processor, juce::AudioProcessorValueTreeState& state,
         const std::atomic<float>& lfo_phase)
      : AudioProcessorEditor(processor), state_(state), scene_(state, lfo_phase) {
    setLookAndFeel(&look_);
    addAndMakeVisible(scene_);

    auto oscillator = Knobs({id::kTune, id::kWidth, id::kGlide});
    oscillator.insert(oscillator.begin(),
                      std::make_unique<WavePicker>(*state.getParameter(id::kWave)));
    int y = kSceneHeight + kGrid;
    int width = AddRow(y, Titled("Oscillator", std::move(oscillator)),
                       Titled("Filter", Knobs({id::kCutoff, id::kResonance})));
    y += kSectionHeight + kMargin;
    width = std::max(
        width,
        AddRow(y, Moving(kLfo, Knobs({id::kRate})),
               Moving(kEnvelope, Knobs({id::kAttack, id::kDecay, id::kSustain, id::kRelease})),
               Titled("Output", Knobs({id::kLevel}))));
    hint_.setComponentID("hint");
    hint_.setFont(look::Type());
    hint_.setColour(juce::Label::textColourId, look::kInk);
    hint_.setJustificationType(juce::Justification::centred);
    hint_.setInterceptsMouseClicks(false, false);
    addAndMakeVisible(hint_);
    Hint({});
    setSize(width, y + kSectionHeight + kGrid + kTextRow + kGrid);
  }

  ~Editor() override { setLookAndFeel(nullptr); }

  void paint(juce::Graphics& g) override { g.drawImage(backdrop_, getLocalBounds().toFloat()); }

  // Draws the backdrop once, at the resolution of a Retina screen: scaling the
  // nebula for every frame of the moon would be slow.
  void resized() override {
    scene_.setBounds(getLocalBounds().removeFromTop(kSceneHeight));
    hint_.setBounds(
        getLocalBounds().withTrimmedBottom(kGrid).removeFromBottom(kTextRow).reduced(kMargin, 0));
    constexpr float kScale = 2.0f;
    backdrop_ = juce::Image(juce::Image::RGB, 2 * getWidth(), 2 * getHeight(), true);
    juce::Graphics g(backdrop_);
    g.addTransform(juce::AffineTransform::scale(kScale));
    g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
    // The nebula is upright, for a phone. Lay it on its side.
    const juce::SharedResourcePointer<look::Art> art;
    const float scale =
        static_cast<float>(getHeight()) / static_cast<float>(art->nebula.getWidth());
    const float length = scale * static_cast<float>(art->nebula.getHeight());
    g.drawImageTransformed(art->nebula,
                           juce::AffineTransform::scale(scale)
                               .rotated(-juce::MathConstants<float>::halfPi)
                               .translated((static_cast<float>(getWidth()) - length) / 2.0f,
                                           static_cast<float>(getHeight())));
    g.setColour(look::kMist);
    g.fillRect(getLocalBounds().withTrimmedTop(kSceneHeight));
  }

 private:
  // Says what the mouse is over, or with nothing to say, how to begin.
  void Hint(const juce::String& text) {
    hint_.setText(text.isNotEmpty() ? text : "Drag LFO or Envelope onto a knob to move it",
                  juce::dontSendNotification);
  }

  std::vector<std::unique_ptr<Control>> Knobs(std::initializer_list<const char*> ids) {
    std::vector<std::unique_ptr<Control>> controls;
    for (const char* id : ids) {
      auto knob = std::make_unique<Knob>(state_, id);
      knob->on_hint = [this](const juce::String& text) { Hint(text); };
      if (knob->routable()) routable_.push_back(knob.get());
      controls.push_back(std::move(knob));
    }
    return controls;
  }

  static std::unique_ptr<Section> Titled(const juce::String& title,
                                         std::vector<std::unique_ptr<Control>> controls) {
    return std::make_unique<Section>(title, nullptr, std::move(controls));
  }

  std::unique_ptr<Section> Moving(const Source& source,
                                  std::vector<std::unique_ptr<Control>> controls) {
    auto handle = std::make_unique<SourceHandle>(source);
    handle->on_drag = [this](const Source& from, const juce::MouseEvent& event, bool dropped) {
      const auto at = event.getEventRelativeTo(this).getPosition();
      for (Knob* knob : routable_) {
        const bool over = getLocalArea(knob, knob->getLocalBounds()).contains(at);
        knob->Offer(dropped ? nullptr : &from, over);
        if (over && dropped) knob->Connect(from);
      }
    };
    handle->on_hover = [this](const Source& from, bool over) {
      for (Knob* knob : routable_) knob->Offer(over ? &from : nullptr);
      const auto invitation = "Drag " + juce::String(from.name) + " onto a lit knob";
      if (over) {
        Hint(invitation);
      } else if (hint_.getText() == invitation) {  // A drop has put up its own.
        Hint({});
      }
    };
    return std::make_unique<Section>(source.name, std::move(handle), std::move(controls));
  }

  // Lays the sections out from the left and returns the width they need.
  template <typename... Sections>
  int AddRow(int y, Sections... sections) {
    int x = kMargin;
    const auto add = [&](std::unique_ptr<Section> section) {
      addAndMakeVisible(*section);
      section->setTopLeftPosition(x, y);
      x += section->getWidth() + kMargin;
      sections_.push_back(std::move(section));
    };
    (add(std::move(sections)), ...);
    return x;
  }

  juce::AudioProcessorValueTreeState& state_;
  look::LookAndFeel look_;
  juce::Image backdrop_;
  Scene scene_;
  juce::Label hint_;
  std::vector<Knob*> routable_;
  std::vector<std::unique_ptr<Section>> sections_;
};

}  // namespace

std::unique_ptr<juce::AudioProcessorEditor> CreateEditor(juce::AudioProcessor& processor,
                                                         juce::AudioProcessorValueTreeState& state,
                                                         const std::atomic<float>& lfo_phase) {
  return std::make_unique<Editor>(processor, state, lfo_phase);
}

}  // namespace moono
