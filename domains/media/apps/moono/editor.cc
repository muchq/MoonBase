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
#include "domains/media/apps/moono/preset_bar.h"
#include "domains/media/libs/audio/dsp/filter.h"
#include "domains/media/libs/audio/dsp/oscillator.h"

namespace moono {
namespace {

using look::kGrid;

constexpr int kMargin = 2 * kGrid;
constexpr int kPad = kGrid;  // Inside a card.
constexpr int kTextRow = 3 * kGrid;
constexpr int kKnob = 7 * kGrid;
constexpr int kDepth = 2 * kGrid;
constexpr int kColumn = kDepth + kKnob + kDepth;
constexpr int kPictureButton = 5 * kGrid;
constexpr int kWideButton = 6 * kGrid;  // Makes the two rows the same width.
constexpr int kNumberButton = 4 * kGrid;
constexpr int kControlHeight = kTextRow + kKnob + kTextRow;
constexpr int kSceneHeight = 24 * kGrid;
constexpr int kSceneTop = kGrid + PresetBar::kHeight + kGrid;
constexpr int kSectionHeight = kPad + kTextRow + kControlHeight + kPad;

juce::Colour ColourOf(const Source& source) {
  return source.index == kLfo.index ? look::kLfoColour : look::kEnvelopeColour;
}

juce::Colour TextColourOf(const Source& source) {
  return source.index == kLfo.index ? look::kLfoColour : look::kEnvelopeText;
}

// A source's mark, in colour and shape: the LFO is round like its moon, the
// envelope is a peak.
void DrawMark(juce::Graphics& g, const Source& source, juce::Point<float> centre,
              juce::Colour colour, bool filled) {
  g.setColour(colour);
  const auto box = juce::Rectangle<float>(kGrid, kGrid).withCentre(centre);
  juce::Path mark;
  if (source.index == kLfo.index) {
    mark.addEllipse(box);
  } else {
    mark.addTriangle(box.getBottomLeft(), {box.getCentreX(), box.getY()}, box.getBottomRight());
  }
  if (filled) {
    g.fillPath(mark);
    return;
  }
  // An empty socket: the light catches its far side.
  const juce::Graphics::ScopedSaveState saved(g);
  const juce::PathStrokeType rim(1.0f);
  const auto far = juce::AffineTransform::translation(0.7f, 0.9f);
  g.setColour(juce::Colours::white);
  g.strokePath(mark, rim, far);
  g.setColour(look::kInk.withAlpha(0.12f));
  g.fillPath(mark);
  g.setColour(colour);
  g.strokePath(mark, rim);
}

juce::String Utf8(const char* text) { return juce::CharPointer_UTF8(text); }

void DrawText(juce::Graphics& g, const juce::String& text, juce::Colour colour,
              juce::Rectangle<int> area, juce::Justification justification) {
  g.setFont(look::Type());
  if (colour != look::kCap) {  // Cut into the surface.
    g.setColour(juce::Colours::white.withAlpha(0.8f));
    g.drawText(text, area.toFloat().translated(0.5f, 0.8f), justification, false);
  }
  g.setColour(colour);
  g.drawText(text, area, justification, false);
}

// A name, a control and its reading, stacked.
class Control : public juce::Component {
 public:
  explicit Control(juce::RangedAudioParameter& parameter)
      : parameter_(parameter), label_(parameter.getName(32)) {}

  // Leaves the card's title out of the name: it is on the card already.
  void ShortenUnder(const juce::String& title) {
    if (label_.startsWith(title + " ")) label_ = label_.substring(title.length() + 1);
  }

  void paint(juce::Graphics& g) final {
    auto area = getLocalBounds();
    DrawText(g, label_, look::kInk, area.removeFromTop(kTextRow), juce::Justification::centred);
    DrawReading(g, area.removeFromBottom(kTextRow));
  }

 protected:
  virtual void DrawReading(juce::Graphics& g, juce::Rectangle<int> area) {
    DrawText(g, parameter_.getCurrentValueAsText(), look::kMuted, area,
             juce::Justification::centred);
  }

  juce::Rectangle<int> Body() const { return getLocalBounds().reduced(0, kTextRow); }
  juce::RangedAudioParameter& parameter_;

 private:
  juce::String label_;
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
    DrawMark(g, source_, centre, routed || isMouseOverOrDragging() ? colour_ : look::kMuted,
             routed);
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
        return DrawText(g, depth->parameter().getCurrentValueAsText(),
                        TextColourOf(depth->source()), area, juce::Justification::centred);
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
    look::Place(g, art_->Handle(getWidth(), getHeight(), ColourOf(source_)), getLocalBounds());
    DrawMark(g, source_, {1.5f * kGrid, static_cast<float>(getHeight()) / 2.0f - 2.0f}, look::kCap,
             true);
    DrawText(g, source_.name, look::kCap,
             getLocalBounds().withTrimmedLeft(5 * kGrid / 2).withTrimmedBottom(4),
             juce::Justification::centredLeft);
  }

  void mouseEnter(const juce::MouseEvent&) override { on_hover(source_, true); }
  void mouseExit(const juce::MouseEvent&) override { on_hover(source_, false); }
  void mouseDrag(const juce::MouseEvent& event) override { on_drag(source_, event, false); }
  void mouseUp(const juce::MouseEvent& event) override { on_drag(source_, event, true); }

 private:
  const Source source_;
  const juce::SharedResourcePointer<look::Art> art_;
};

// One option of a choice, as a picture of it.
class ChoiceButton final : public juce::Button {
 public:
  // Draws in the colour already set.
  using Picture = std::function<void(juce::Graphics&, juce::Rectangle<int>)>;

  ChoiceButton(const juce::String& name, Picture picture)
      : Button(name), picture_(std::move(picture)) {
    setClickingTogglesState(true);
    setRadioGroupId(1);
    setWantsKeyboardFocus(false);  // The host's keys may be playing notes.
  }

 private:
  void paintButton(juce::Graphics& g, bool highlighted, bool pressed) override {
    const bool down = getToggleState() || pressed;
    look::Place(g, art_->Key(getWidth(), getHeight(), down), getLocalBounds());
    g.setColour(getToggleState() ? look::kBlue : highlighted ? look::kInk : look::kMuted);
    picture_(g, getLocalBounds().translated(0, down ? 1 : 0));
  }

  const Picture picture_;
  const juce::SharedResourcePointer<look::Art> art_;
};

// Lines through points in a unit square, drawn at a button's middle.
void DrawSketch(juce::Graphics& g, juce::Rectangle<int> area, juce::Path path) {
  const auto box = area.toFloat().withSizeKeepingCentre(3.0f * kGrid, 2.0f * kGrid);
  path.applyTransform(juce::AffineTransform::scale(box.getWidth(), box.getHeight())
                          .translated(box.getX(), box.getY()));
  g.strokePath(path, juce::PathStrokeType(look::kStroke, juce::PathStrokeType::curved,
                                          juce::PathStrokeType::rounded));
}

ChoiceButton::Picture Cycles(Wave wave, float width, bool backwards = false) {
  return [=](juce::Graphics& g, juce::Rectangle<int> area) {
    constexpr int kSteps = 256;  // Enough that a jump looks vertical.
    constexpr float kCycles = 2.0f;
    juce::Path path;
    for (int i = 0; i <= kSteps; ++i) {
      const float along = static_cast<float>(i) / kSteps;
      const float phase = std::fmod((backwards ? 1.0f - along : along) * kCycles, 1.0f);
      const juce::Point<float> point(along, (1.0f - audio::WaveShape(wave, phase, width)) / 2.0f);
      i == 0 ? path.startNewSubPath(point) : path.lineTo(point);
    }
    DrawSketch(g, area, path);
  };
}

ChoiceButton::Picture Words(const juce::String& text) {
  return [=](juce::Graphics& g, juce::Rectangle<int> area) {
    g.setFont(look::Type());
    g.drawText(text, area, juce::Justification::centred, false);
  };
}

ChoiceButton::Picture Steps() {
  return [](juce::Graphics& g, juce::Rectangle<int> area) {
    juce::Path path;
    float x = 0.0f;
    for (float y : {0.6f, 0.0f, 1.0f, 0.3f}) {
      x == 0.0f ? path.startNewSubPath(x, y) : path.lineTo(x, y);
      path.lineTo(x += 0.25f, y);
    }
    DrawSketch(g, area, path);
  };
}

// One note sliding up to the next, joined to it or after a gap.
ChoiceButton::Picture Slide(bool joined) {
  return [=](juce::Graphics& g, juce::Rectangle<int> area) {
    juce::Path path;
    path.startNewSubPath(0.0f, 1.0f);
    path.lineTo(joined ? 0.35f : 0.15f, 1.0f);
    if (!joined) path.startNewSubPath(0.5f, 1.0f);
    path.lineTo(0.75f, 0.0f);
    path.lineTo(1.0f, 0.0f);
    DrawSketch(g, area, path);
  };
}

// Buttons for a parameter's choices, side by side.
class Picker final : public Control {
 public:
  Picker(juce::RangedAudioParameter& parameter, int button_width,
         std::vector<ChoiceButton::Picture> pictures)
      : Control(parameter),
        button_width_(button_width),
        attachment_(parameter, [this](float value) { Show(value); }) {
    const auto id = parameter.getParameterID();
    const auto names = parameter.getAllValueStrings();
    jassert(names.size() == static_cast<int>(pictures.size()));
    setComponentID(id);
    for (size_t i = 0; i < pictures.size(); ++i) {
      const auto& name = names[static_cast<int>(i)];
      auto& button =
          buttons_.emplace_back(std::make_unique<ChoiceButton>(name, std::move(pictures[i])));
      button->setComponentID(id + " " + name);
      button->onClick = [this, i] {
        if (buttons_[i]->getToggleState())
          attachment_.setValueAsCompleteGesture(static_cast<float>(i));
      };
      addAndMakeVisible(*button);
    }
    setSize(names.size() * button_width, kControlHeight);
    attachment_.sendInitialUpdate();
  }

  void resized() override {
    auto area = Body();
    for (auto& button : buttons_) button->setBounds(area.removeFromLeft(button_width_));
  }

 private:
  void Show(float value) {
    buttons_[static_cast<size_t>(juce::roundToInt(value))]->setToggleState(
        true, juce::dontSendNotification);
    repaint();
  }

  const int button_width_;
  std::vector<std::unique_ptr<ChoiceButton>> buttons_;
  juce::ParameterAttachment attachment_;
};

// The sky. The mist along the bottom is the filter's response from 20 Hz to
// 20 kHz, and the fainter bank behind it sketches one note's envelope. The
// planet stands at the cutoff, higher with more resonance, and dragging it sets
// both. Its moon goes round once for each cycle of the LFO.
class Scene final : public juce::Component, private juce::Timer {
 public:
  Scene(juce::AudioProcessorValueTreeState& state, const std::atomic<float>& lfo_phase)
      : patch_(state),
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
    drawn_ = patch_.Read();
    g.setColour(look::kVeil);
    g.fillPath(EnvelopeBank());
    {
      const juce::Graphics::ScopedSaveState saved(g);
      g.addTransform(AroundPlanet());
      const float angle = juce::MathConstants<float>::twoPi * lfo_phase_;
      const juce::Point<float> moon(kOrbitWidth * std::cos(angle), kOrbitHeight * std::sin(angle));
      const bool in_front = moon.y >= 0.0f;
      if (!in_front) DrawMoon(g, moon);
      g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
      g.setOpacity(1.0f);  // Not the last colour's.
      g.drawImage(art_->planet(),
                  juce::Rectangle<float>(4.5f * kPlanet, 2.25f * kPlanet).withCentre({}));
      if (in_front) DrawMoon(g, moon);
    }
    g.setColour(look::kMist);
    g.fillPath(FilterMist());
    look::Place(g, art_->Glass(), getLocalBounds());
  }

 private:
  static constexpr float kLowHz = 20.0f;
  static constexpr float kHighHz = 20000.0f;
  static constexpr float kPlanet = 3.0f * kGrid;  // Its radius, without the rings.
  // Where the planet stands without resonance, and how far full resonance lifts
  // it, as parts of the height.
  static constexpr float kPlanetLow = 0.4f;
  static constexpr float kPlanetClimb = 0.2f;
  static constexpr float kMoon = 0.16f * kPlanet;  // Its radius.
  // Half the moon's orbit, which lies along the rings, as in TippyCasts.
  static constexpr float kOrbitWidth = 2.65f * kPlanet;
  static constexpr float kOrbitHeight = 0.29f * kOrbitWidth;

  void timerCallback() override {
    const Patch patch = patch_.Read();
    const float phase = lfo_phase_;
    if (patch != seen_) {
      repaint();
    } else if (phase != seen_phase_) {
      repaint(Orbit());
    }
    seen_ = patch;
    seen_phase_ = phase;
  }

  // From the planet's centre and the plane of its rings.
  juce::AffineTransform AroundPlanet() const {
    return juce::AffineTransform::rotation(juce::degreesToRadians(-24.0f)).translated(Planet());
  }

  // All the moon can cover: a box round its orbit, whose corners leave room for
  // the moon itself.
  juce::Rectangle<int> Orbit() const {
    return juce::Rectangle<float>(2.0f * kOrbitWidth, 2.0f * kOrbitHeight)
        .withCentre({})
        .transformedBy(AroundPlanet())
        .getSmallestIntegerContainer();
  }

  static void DrawMoon(juce::Graphics& g, juce::Point<float> centre) {
    const auto light = centre + juce::Point<float>(-0.65f, -0.36f) * kMoon;
    juce::ColourGradient shade(juce::Colours::white, light, look::kLfoColour,
                               light.translated(1.45f * kMoon, 0.0f), true);
    shade.addColour(0.35, juce::Colours::cyan);
    g.setGradientFill(shade);
    g.fillEllipse(juce::Rectangle<float>(2.0f * kMoon, 2.0f * kMoon).withCentre(centre));
  }

  juce::Point<float> Planet() const {
    const Patch patch = patch_.Read();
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
          audio::LowPass::Magnitude(hz, drawn_.cutoff_hz, drawn_.resonance), -60.0f);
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

  const PatchReader patch_;
  const std::atomic<float>& lfo_phase_;
  juce::ParameterAttachment cutoff_;
  juce::ParameterAttachment resonance_;
  juce::Point<float> grip_;  // From where the mouse holds the planet to its centre.
  Patch drawn_;
  // What the timer last saw. Painting can't keep this: it may cover only a part.
  Patch seen_ = patch_.Read();
  float seen_phase_ = lfo_phase_;
  const juce::SharedResourcePointer<look::Art> art_;
};

// A card of controls, under a title or the handle of the source they shape.
class Section final : public juce::Component {
 public:
  Section(const juce::String& title, std::unique_ptr<juce::Component> handle,
          std::vector<std::unique_ptr<Control>> controls)
      : title_(title), handle_(std::move(handle)), controls_(std::move(controls)) {
    int x = kPad;
    for (auto& control : controls_) {
      control->ShortenUnder(title);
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
         Presets& presets, const std::atomic<float>& lfo_phase)
      : AudioProcessorEditor(processor),
        state_(state),
        presets_(presets),
        scene_(state, lfo_phase) {
    setLookAndFeel(&look_);
    addAndMakeVisible(presets_);
    presets_.on_hint = [this](const juce::String& text) { Hint(text); };
    addAndMakeVisible(scene_);

    auto oscillator = Knobs({id::kTune, id::kWidth});
    oscillator.insert(oscillator.begin(),
                      Pick(id::kWave, kPictureButton,
                           {Cycles(Wave::kSaw, 0.7f), Cycles(Wave::kPulse, 0.7f),
                            Cycles(Wave::kTriangle, 0.7f)}));
    auto sub = Knobs({id::kSubLevel});
    sub.insert(sub.begin(), Pick(id::kSubOctave, kNumberButton,
                                 {Words(Utf8("\u22121")), Words(Utf8("\u22122"))}));
    sub.insert(sub.begin(), Pick(id::kSubShape, kPictureButton,
                                 {Cycles(Wave::kPulse, 0.5f), Cycles(Wave::kTriangle, 0.5f),
                                  Cycles(Wave::kSine, 0.5f)}));
    auto glide = Knobs({id::kGlide});
    glide.push_back(Pick(id::kGlideMode, kWideButton, {Slide(true), Slide(false)}));

    auto lfo = Knobs({id::kRate});
    lfo.insert(lfo.begin(),
               Pick(id::kShape, kWideButton,
                    {Cycles(Wave::kTriangle, 0.5f), Cycles(Wave::kPulse, 0.5f),
                     Cycles(Wave::kSaw, 0.5f), Cycles(Wave::kSaw, 0.5f, true), Steps()}));

    // The sound's path, then what moves it.
    int y = kSceneTop + kSceneHeight + kMargin;
    int width =
        AddRow(y, Titled("Oscillator", std::move(oscillator)), Titled("Sub", std::move(sub)),
               Titled("Filter", Knobs({id::kCutoff, id::kResonance})),
               Titled("Output", Knobs({id::kLevel})));
    y += kSectionHeight + kMargin;
    width = std::max(
        width,
        AddRow(y, Titled("Glide", std::move(glide)), Moving(kLfo, std::move(lfo)),
               Moving(kEnvelope, Knobs({id::kAttack, id::kDecay, id::kSustain, id::kRelease}))));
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

  void resized() override {
    presets_.setTopLeftPosition((getWidth() - presets_.getWidth()) / 2, kGrid);
    scene_.setBounds(kMargin, kSceneTop, getWidth() - 2 * kMargin, kSceneHeight);
    hint_.setBounds(
        getLocalBounds().withTrimmedBottom(kGrid).removeFromBottom(kTextRow).reduced(kMargin, 0));
    look::Art::Layout layout{getLocalBounds(), scene_.getBounds(), {}};
    for (const auto& section : sections_) layout.cards.push_back(section->getBounds());
    backdrop_ = art_->Backdrop(layout);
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

  std::unique_ptr<Control> Pick(const char* id, int button_width,
                                std::vector<ChoiceButton::Picture> pictures) {
    return std::make_unique<Picker>(*state_.getParameter(id), button_width, std::move(pictures));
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
  juce::SharedResourcePointer<look::Art> art_;
  juce::Image backdrop_;
  PresetBar presets_;
  Scene scene_;
  juce::Label hint_;
  std::vector<Knob*> routable_;
  std::vector<std::unique_ptr<Section>> sections_;
};

}  // namespace

std::unique_ptr<juce::AudioProcessorEditor> CreateEditor(juce::AudioProcessor& processor,
                                                         juce::AudioProcessorValueTreeState& state,
                                                         Presets& presets,
                                                         const std::atomic<float>& lfo_phase) {
  return std::make_unique<Editor>(processor, state, presets, lfo_phase);
}

}  // namespace moono
