#include "domains/media/libs/audio/ui/controls.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace audio {
namespace {

using look::kGrid;

constexpr float kUnusedAlpha = 0.4f;  // Of a control the sound does not use.

juce::String Utf8(const char* text) { return juce::CharPointer_UTF8(text); }

// A source's mark, in colour and shape: see Source.
void DrawMark(juce::Graphics& g, const look::Theme& theme, const SourceView& source,
              juce::Point<float> centre, juce::Colour colour, bool filled) {
  g.setColour(colour);
  const auto box = juce::Rectangle<float>(kGrid, kGrid).withCentre(centre);
  juce::Path mark;
  if (source.mark == SourceView::Mark::kCircle) {
    mark.addEllipse(box);
  } else if (source.mark == SourceView::Mark::kDiamond) {
    mark.addQuadrilateral(box.getCentreX(), box.getY(), box.getRight(), box.getCentreY(),
                          box.getCentreX(), box.getBottom(), box.getX(), box.getCentreY());
  } else if (source.mark == SourceView::Mark::kStar) {
    mark.addStar(centre, 5, 0.27f * kGrid, 0.62f * kGrid);
  } else if (source.mark == SourceView::Mark::kSquare) {
    mark.addRectangle(box.reduced(0.5f));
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
  g.setColour(theme.edge);
  g.strokePath(mark, rim, far);
  g.setColour(theme.ink.withAlpha(0.12f));
  g.fillPath(mark);
  g.setColour(colour);
  g.strokePath(mark, rim);
}

// Lines through points in a unit square, drawn at a button's middle.
void DrawSketch(juce::Graphics& g, juce::Rectangle<int> area, juce::Path path) {
  const auto box = area.toFloat().withSizeKeepingCentre(3.0f * kGrid, 2.0f * kGrid);
  path.applyTransform(juce::AffineTransform::scale(box.getWidth(), box.getHeight())
                          .translated(box.getX(), box.getY()));
  g.strokePath(path, juce::PathStrokeType(look::kStroke, juce::PathStrokeType::curved,
                                          juce::PathStrokeType::rounded));
}

}  // namespace

void DrawText(juce::Graphics& g, const look::Theme& theme, const juce::String& text,
              juce::Colour colour, juce::Rectangle<int> area, juce::Justification justification) {
  g.setFont(look::Type());
  if (colour != theme.name && !theme.flat) {  // Cut into the surface.
    g.setColour(theme.edge.withAlpha(0.8f));
    g.drawText(text, area.toFloat().translated(0.5f, 0.8f), justification, false);
  }
  g.setColour(colour);
  g.drawText(text, area, justification, false);
}

void Control::paint(juce::Graphics& g) {
  const look::Theme& theme = look::ThemeOf(*this);
  auto area = getLocalBounds();
  DrawText(g, theme, label_, theme.ink, area.removeFromTop(kTextRow), juce::Justification::centred);
  DrawReading(g, area.removeFromBottom(kTextRow));
}

void Control::SetUnused(const juce::String& why) {
  unused_ = why;
  repaint();
}

void Control::DrawReading(juce::Graphics& g, juce::Rectangle<int> area) {
  const look::Theme& theme = look::ThemeOf(*this);
  DrawText(g, theme, in_use() ? parameter_.getCurrentValueAsText() : unused_, theme.muted, area,
           juce::Justification::centred);
}

DepthDial::DepthDial(const SourceView& source, const RouteView& route,
                     juce::RangedAudioParameter& parameter)
    : Slider(RotaryVerticalDrag, NoTextBox),
      source_(source),
      route_(route),
      parameter_(parameter),
      attachment_(parameter, *this) {
  setComponentID(parameter.getParameterID());
  setTitle(parameter.getName(32));
  setDoubleClickReturnValue(true, 0.0);  // Unroutes it.
}

void DepthDial::paint(juce::Graphics& g) {
  const look::Theme& theme = look::ThemeOf(*this);
  const bool routed = depth() != 0.0f;
  const auto centre =
      getLocalBounds().toFloat().removeFromBottom(static_cast<float>(kDepth)).getCentre();
  DrawMark(g, theme, source_, centre,
           in_use_ && (routed || isMouseOverOrDragging()) ? source_.colour : theme.muted, routed);
  if (depth() < 0.0f)
    g.fillRect(juce::Rectangle<float>(static_cast<float>(kDepth), 2.0f)
                   .withCentre(centre.translated(0.0f, 0.75f * kGrid)));
}

juce::String DepthDial::Hint() const {
  const juce::String route = source_.name + Utf8(" \u2192 ") + route_.name;
  if (depth() == 0.0f) return route + Utf8(" \u00b7 drag \u2195 to connect");
  return route + Utf8(" \u00b7 ") + parameter_.getCurrentValueAsText() +
         Utf8(" \u00b7 drag \u2195 \u00b7 double-click to remove");
}

void DepthDial::SetInUse(bool in_use) {
  in_use_ = in_use;
  setAlpha(in_use ? 1.0f : kUnusedAlpha);
}

Knob::Knob(juce::AudioProcessorValueTreeState& state, const juce::String& id,
           const std::vector<SourceView>& sources, const RouteView* route)
    : Control(*state.getParameter(id)), attachment_(parameter_, slider_), route_(route) {
  slider_.setComponentID(id);
  slider_.setTitle(parameter_.getName(32));
  slider_.onValueChange = [this] { repaint(); };
  slider_.addMouseListener(this, false);
  addAndMakeVisible(slider_);
  if (route_ != nullptr) {
    jassert(sources.size() <= 5);
    for (const auto& source : sources) {
      auto& dial = depths_.emplace_back(std::make_unique<DepthDial>(
          source, *route_, *state.getParameter(route_->ids[source.index])));
      dial->onValueChange = [this, shown = dial.get()] {
        if (shown->isMouseOverOrDragging()) on_hint(shown->Hint());
        repaint();
      };
      dial->addMouseListener(this, false);
      addAndMakeVisible(*dial);
    }
  }
  setSize(kColumn, kControlHeight);
}

Knob::~Knob() { juce::Desktop::getInstance().removeGlobalMouseListener(this); }

void Knob::Connect(const SourceView& source) {
  const auto& dial = *depths_[source.index];
  if (dial.depth() == 0.0f) {
    auto& depth = dial.parameter();
    depth.beginChangeGesture();
    depth.setValueNotifyingHost(depth.convertTo0to1(route_->starts[source.index]));
    depth.endChangeGesture();
  }
  on_hint(dial.Hint());
}

void Knob::Offer(const SourceView* source, bool over) {
  offered_ = source == nullptr ? std::nullopt
                               : std::optional(source->colour.withAlpha(over ? 1.0f : 0.4f));
  repaint();
}

void Knob::SetUnused(const juce::String& why) {
  Control::SetUnused(why);
  slider_.setAlpha(in_use() ? 1.0f : kUnusedAlpha);
  slider_.in_use = in_use();
  for (auto& depth : depths_) depth->SetInUse(in_use());
}

void Knob::resized() {
  slider_.setBounds(Body().withSizeKeepingCentre(kKnob, kKnob));
  // The first and fourth on the left, the second and third on the right, and the fifth in
  // the gap at the bottom of the ring.
  auto body = Body();
  auto left = body.removeFromLeft(kDepth), right = body.removeFromRight(kDepth);
  const size_t count = depths_.size();
  if (count > 4)
    depths_[4]->setBounds(slider_.getBounds()
                              .removeFromBottom(kDepth)
                              .withSizeKeepingCentre(3 * kGrid, kDepth)
                              .translated(0, kGrid / 2));  // Clear of the cap and its shadow.
  if (count > 3) depths_[3]->setBounds(left.removeFromTop(3 * kGrid));
  if (count > 2) depths_[1]->setBounds(right.removeFromTop(3 * kGrid));
  if (count > 1) depths_[count > 2 ? 2 : 1]->setBounds(right);
  if (count > 0) depths_[0]->setBounds(left);
}

void Knob::paintOverChildren(juce::Graphics& g) {
  const look::Theme& theme = look::ThemeOf(*this);
  const auto dial = slider_.getBounds().toFloat();
  const auto travel = slider_.getRotaryParameters();
  if (offered_) look::DrawArc(g, dial, 0.0f, travel, 0.0f, 1.0f, *offered_);
  // More than three get thinner to share the room.
  const auto routed =
      std::ranges::count_if(depths_, [](const auto& depth) { return depth->depth() != 0.0f; });
  const float step = 3.0f * (look::kStroke + 1.0f) / static_cast<float>(std::max<long>(routed, 3));
  float inset = 0.0f;
  for (const auto& depth : depths_) {
    if (depth->depth() == 0.0f) continue;
    const float a = depth->source().both_ways ? Position(-depth->depth()) : Position(0.0f);
    const float b = Position(depth->depth());
    look::DrawArc(g, dial, inset += step, travel, std::min(a, b), std::max(a, b),
                  unused_.isEmpty() ? depth->source().colour : theme.muted.withAlpha(kUnusedAlpha),
                  true, step * look::kStroke / (look::kStroke + 1.0f));
  }
}

void Knob::DrawReading(juce::Graphics& g, juce::Rectangle<int> area) {
  if (typing()) return;
  const look::Theme& theme = look::ThemeOf(*this);
  for (const auto& depth : depths_)
    if (depth->isMouseOverOrDragging())
      return DrawText(g, theme, depth->parameter().getCurrentValueAsText(), depth->source().text,
                      area, juce::Justification::centred);
  if (!in_use() && slider_.isMouseOverOrDragging())
    return DrawText(g, theme, parameter_.getCurrentValueAsText(), theme.muted, area,
                    juce::Justification::centred);
  Control::DrawReading(g, area);
}

juce::Rectangle<int> Knob::Reading() const { return getLocalBounds().removeFromBottom(kTextRow); }

juce::MouseCursor Knob::getMouseCursor() {
  return Reading().contains(getMouseXYRelative()) ? juce::MouseCursor::IBeamCursor
                                                  : juce::MouseCursor::NormalCursor;
}

void Knob::Type() {
  if (typed_ == nullptr) {
    typed_ = std::make_unique<juce::TextEditor>();
    typed_->setComponentID(id() + " typed");
    typed_->setTitle(parameter_.getName(32));
    typed_->setPopupMenuEnabled(false);
    typed_->setJustification(juce::Justification::centred);
    typed_->onReturnKey = [this] { TakeTyped(); };
    typed_->onEscapeKey = [this] { StopTyping(); };
    typed_->onFocusLost = [this] { TakeTyped(); };
  }
  addAndMakeVisible(*typed_);
  typed_->setColour(juce::TextEditor::backgroundColourId, look::ThemeOf(*this).menu);
  typed_->setBounds(Reading());
  typed_->applyFontToAllText(look::Type());
  shown_ = parameter_.getCurrentValueAsText();
  typed_->setText(shown_, juce::dontSendNotification);
  typed_->selectAll();
  typed_->grabKeyboardFocus();
  // Nothing else wants the keys, so a click elsewhere wouldn't take them away.
  juce::Desktop::getInstance().addGlobalMouseListener(this);
  repaint();
}

void Knob::TakeTyped() {
  if (!typing()) return;
  auto text = typed_->getText().trim().replaceCharacter(juce::juce_wchar{0x2212}, '-');
  StopTyping();
  if (text == shown_) return;
  // A number by itself is in the unit that was there, unless there is no such value: 500 is in
  // Hz, even over 8 kHz.
  const juce::String number("+-.0123456789");
  if (text.isNotEmpty() && text.containsOnly(number) && shown_.containsAnyOf("0123456789")) {
    const auto unit = shown_.trimCharactersAtStart(number), most = parameter_.getText(1.0f, 0);
    if (most.trimCharactersAtStart(number) != unit || text.getFloatValue() <= most.getFloatValue())
      text << unit;
  }
  const float value = parameter_.getValueForText(text);
  // Without a number it has to be a word that the control reads as.
  if (!text.containsAnyOf("0123456789") && !text.equalsIgnoreCase(parameter_.getText(value, 0)))
    return;
  parameter_.beginChangeGesture();
  parameter_.setValueNotifyingHost(std::clamp(value, 0.0f, 1.0f));
  parameter_.endChangeGesture();
}

void Knob::StopTyping() {
  if (!typing()) return;
  juce::Desktop::getInstance().removeGlobalMouseListener(this);
  removeChildComponent(typed_.get());
  repaint();
}

void Knob::mouseDown(const juce::MouseEvent& event) {
  if (typing()) {
    if (event.eventComponent != typed_.get() && !typed_->isParentOf(event.eventComponent))
      TakeTyped();
  }
}

// Not as it goes down, which every listener on the desktop hears of after this, and it would
// be a click elsewhere.
void Knob::mouseUp(const juce::MouseEvent& event) {
  repaint();
  if (!typing() && event.eventComponent == this && Reading().contains(event.getPosition()) &&
      Reading().contains(event.getMouseDownPosition()))
    Type();
}

void Knob::mouseMove(const juce::MouseEvent& event) {
  const bool over = event.eventComponent == this && Reading().contains(event.getPosition());
  if (over == over_reading_) return;
  over_reading_ = over;
  on_hint(over ? parameter_.getName(32) + Utf8(" \u00b7 click to type a value") : juce::String());
}

void Knob::mouseEnter(const juce::MouseEvent& event) {
  if (const auto* dial = dynamic_cast<DepthDial*>(event.eventComponent)) on_hint(dial->Hint());
  repaint();
}

void Knob::mouseExit(const juce::MouseEvent& event) {
  if (std::exchange(over_reading_, false) ||
      dynamic_cast<DepthDial*>(event.eventComponent) != nullptr)
    on_hint({});
  repaint();
}

float Knob::Position(float depth) const {
  const auto value = static_cast<float>(slider_.getValue());
  const auto& range = parameter_.getNormalisableRange();
  return range.convertTo0to1(juce::jlimit(
      range.start, range.end, route_->octaves ? value * std::exp2(depth) : value + depth));
}

SourceHandle::SourceHandle(const SourceView& source) : source_(source) {
  setComponentID(source.name + " source");
  setTitle(source.name + " source");  // A knob can have the same name.
  setMouseCursor(juce::MouseCursor::DraggingHandCursor);
  // Its mark, its name and as much room again.
  const float width =
      3.5f * kGrid + juce::GlyphArrangement::getStringWidth(juce::Font(look::Type()), source.name);
  const int cells = static_cast<int>(std::ceil(width / kGrid));
  setSize(std::max(kColumn, cells * kGrid), kTextRow);
}

void SourceHandle::paint(juce::Graphics& g) {
  const look::Theme& theme = look::ThemeOf(*this);
  look::Place(g, parts_->Handle(getWidth(), getHeight(), source_.colour), getLocalBounds());
  DrawMark(g, theme, source_, {1.5f * kGrid, static_cast<float>(getHeight()) / 2.0f - 2.0f},
           theme.name, true);
  DrawText(g, theme, source_.name, theme.name,
           getLocalBounds().withTrimmedLeft(5 * kGrid / 2).withTrimmedBottom(4),
           juce::Justification::centredLeft);
}

Sketch Cycles(Wave wave, float width, bool backwards) {
  return [=](juce::Graphics& g, juce::Rectangle<int> area) {
    constexpr int kSteps = 256;  // Enough that a jump looks vertical.
    constexpr float kCycles = 2.0f;
    juce::Path path;
    for (int i = 0; i <= kSteps; ++i) {
      const float along = static_cast<float>(i) / kSteps;
      const float phase = std::fmod((backwards ? 1.0f - along : along) * kCycles, 1.0f);
      const juce::Point<float> point(along, (1.0f - WaveShape(wave, phase, width)) / 2.0f);
      i == 0 ? path.startNewSubPath(point) : path.lineTo(point);
    }
    DrawSketch(g, area, path);
  };
}

Sketch Response(FilterType type) {
  return [=](juce::Graphics& g, juce::Rectangle<int> area) {
    constexpr int kSteps = 64;  // Even, for a notch to reach the bottom.
    // Two octaves each way, with just enough resonance for corners.
    const FilterSettings settings{type, FilterSlope::k24, 1.0f, 0.5f};
    juce::Path path;
    for (int i = 0; i <= kSteps; ++i) {
      const float along = static_cast<float>(i) / kSteps;
      const float gain = Filter::Magnitude(std::exp2(4.0f * along - 2.0f), settings);
      const juce::Point<float> point(along, 1.0f - std::min(gain, 1.0f));
      i == 0 ? path.startNewSubPath(point) : path.lineTo(point);
    }
    DrawSketch(g, area, path);
  };
}

Sketch Words(const juce::String& text) {
  return [=](juce::Graphics& g, juce::Rectangle<int> area) {
    g.setFont(look::Type());
    g.drawText(text, area, juce::Justification::centred, false);
  };
}

Sketch Showing(const juce::String& text) {
  return [&text](juce::Graphics& g, juce::Rectangle<int> area) {
    g.setFont(look::Type());
    g.drawText(text, area.reduced(look::kGrid, 0), juce::Justification::centred, true);
  };
}

Sketch Steps() {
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

Sketch Plot(std::function<float(float)> level) {
  return [=](juce::Graphics& g, juce::Rectangle<int> area) {
    constexpr int kSteps = 128;
    juce::Path path;
    for (int i = 0; i <= kSteps; ++i) {
      const float along = static_cast<float>(i) / kSteps;
      const juce::Point<float> point(along, 0.5f - 0.5f * level(along));
      i == 0 ? path.startNewSubPath(point) : path.lineTo(point);
    }
    DrawSketch(g, area, path);
  };
}

Sketch Swinging(LfoShape shape) {
  std::vector<float> levels;
  Lfo lfo;
  for (int i = 0; i <= 128; ++i) levels.push_back(lfo.Next(shape, 5.0f, 128.0f, 1.0f));
  return Plot([=](float along) { return levels[static_cast<size_t>(along * 128.0f)]; });
}

Sketch Slide(bool joined) {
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

Key::Key(const juce::String& id, const juce::String& title, Sketch picture,
         std::function<void()> action)
    : Button(title), picture_(std::move(picture)) {
  setComponentID(id);
  setWantsKeyboardFocus(false);  // The host's keys may be playing notes.
  onClick = std::move(action);
}

void Key::paintButton(juce::Graphics& g, bool highlighted, bool pressed) {
  const look::Theme& theme = look::ThemeOf(*this);
  const bool down = getToggleState() || pressed;
  if (theme.flat) return PaintFlat(g, theme, highlighted, pressed);
  look::Place(g, parts_->Key(theme, getWidth(), getHeight(), down), getLocalBounds());
  g.setColour(getToggleState() ? theme.blue : highlighted ? theme.ink : theme.muted);
  picture_(g, getLocalBounds().translated(0, down ? 1 : 0));
  if (!hasKeyboardFocus(false)) return;
  g.setColour(theme.blue);
  g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(1.5f), 4.0f, 1.5f);
}

// Those that are joined have a line between them, and round corners at the ends only. Two that
// aren't have a gap.
void Key::PaintFlat(juce::Graphics& g, const look::Theme& theme, bool highlighted, bool pressed) {
  const bool on = getToggleState(), left = !isConnectedOnLeft(), right = !isConnectedOnRight();
  const auto area = getLocalBounds().withTrimmedRight(1).withTrimmedLeft(left ? 1 : 0).toFloat();
  juce::Path face;
  face.addRoundedRectangle(area.getX(), area.getY(), area.getWidth(), area.getHeight(), 3.0f, 3.0f,
                           left, right, left, right);
  const auto colour = on ? theme.blue : theme.key;
  g.setColour(pressed       ? colour.darker(0.3f)
              : highlighted ? colour.interpolatedWith(theme.ink, 0.08f)
                            : colour);
  g.fillPath(face);
  g.setColour(on ? theme.name : theme.ink);
  picture_(g, getLocalBounds());
  if (!hasKeyboardFocus(false)) return;
  g.setColour(on ? theme.name : theme.blue);
  g.drawRoundedRectangle(area.reduced(1.0f), 2.0f, 2.0f);
}

void OpenMenu(juce::PopupMenu menu, Key& key) {
  menu.showMenuAsync(juce::PopupMenu::Options()
                         .withTargetComponent(key)
                         .withParentComponent(key.getTopLevelComponent())
                         .withMinimumWidth(key.getWidth()));
}

// One option, as a picture of it.
class Picker::Button final : public juce::Button {
 public:
  Button(const juce::String& name, Sketch sketch) : juce::Button(name), sketch_(std::move(sketch)) {
    setClickingTogglesState(true);
    setRadioGroupId(1);
    setWantsKeyboardFocus(false);  // The host's keys may be playing notes.
  }

 private:
  void paintButton(juce::Graphics& g, bool highlighted, bool pressed) override {
    const look::Theme& theme = look::ThemeOf(*this);
    const bool down = getToggleState() || pressed;
    look::Place(g, parts_->Key(theme, getWidth(), getHeight(), down), getLocalBounds());
    g.setColour(getToggleState() ? theme.blue : highlighted ? theme.ink : theme.muted);
    sketch_(g, getLocalBounds().translated(0, down ? 1 : 0));
  }

  const Sketch sketch_;
  const juce::SharedResourcePointer<look::Parts> parts_;
};

Picker::Picker(juce::RangedAudioParameter& parameter, int button_width,
               std::vector<Sketch> sketches)
    : Control(parameter),
      button_width_(button_width),
      attachment_(parameter, [this](float value) { Show(value); }) {
  const auto id = parameter.getParameterID();
  const auto names = parameter.getAllValueStrings();
  jassert(names.size() == static_cast<int>(sketches.size()));
  setComponentID(id);
  for (size_t i = 0; i < sketches.size(); ++i) {
    const auto& name = names[static_cast<int>(i)];
    auto& button = buttons_.emplace_back(std::make_unique<Button>(name, std::move(sketches[i])));
    button->setComponentID(id + " " + name);
    button->setTitle(parameter.getName(32) + " " + name);
    button->onClick = [this, i] {
      if (buttons_[i]->getToggleState())
        attachment_.setValueAsCompleteGesture(static_cast<float>(i));
    };
    addAndMakeVisible(*button);
  }
  setSize(names.size() * button_width, kControlHeight);
  attachment_.sendInitialUpdate();
}

Picker::~Picker() = default;

void Picker::resized() {
  auto area = Body();
  for (auto& button : buttons_) button->setBounds(area.removeFromLeft(button_width_));
}

void Picker::Show(float value) {
  buttons_[static_cast<size_t>(juce::roundToInt(value))]->setToggleState(
      true, juce::dontSendNotification);
  repaint();
}

Dropdown::Dropdown(juce::RangedAudioParameter& parameter, int width, std::vector<Sketch> sketches)
    : Control(parameter),
      sketches_(std::move(sketches)),
      attachment_(parameter, [this](float value) {
        choice_ = static_cast<size_t>(juce::roundToInt(value));
        repaint();
      }) {
  const auto id = parameter.getParameterID();
  jassert(parameter.getAllValueStrings().size() == static_cast<int>(sketches_.size()));
  setComponentID(id);
  const auto picture = [this](juce::Graphics& g, juce::Rectangle<int> area) {
    area.reduce(kGrid, 0);
    look::DrawChevron(g, area.removeFromRight(2 * kGrid).toFloat().getCentre(), 0.0f);
    g.setColour(in_use() ? look::ThemeOf(*this).blue : look::ThemeOf(*this).muted);
    sketches_[choice_](g, area);
  };
  key_ = std::make_unique<Key>(id + " menu", parameter.getName(32), picture,
                               [this] { OpenMenu(Menu(), *key_); });
  addAndMakeVisible(*key_);
  setSize(width, kControlHeight);
  attachment_.sendInitialUpdate();
}

Dropdown::~Dropdown() = default;

juce::PopupMenu Dropdown::Menu() {
  juce::PopupMenu menu;
  const auto names = parameter_.getAllValueStrings();
  for (int i = 0; i < names.size(); ++i)
    // JUCE runs an action a moment after the click, when the editor may be gone.
    menu.addItem(names[i], true, static_cast<size_t>(i) == choice_,
                 [self = SafePointer<Dropdown>(this), i] {
                   if (self != nullptr)
                     self->attachment_.setValueAsCompleteGesture(static_cast<float>(i));
                 });
  return menu;
}

void Dropdown::SetUnused(const juce::String& why) {
  Control::SetUnused(why);
  key_->setAlpha(in_use() ? 1.0f : kUnusedAlpha);
}

void Dropdown::resized() { key_->setBounds(Body()); }

Fold::Fold(const juce::String& id, const juce::String& title, const Switches& switches)
    : Button(title), title_(title), parts_(switches.size()) {
  setComponentID(id);
  setClickingTogglesState(true);
  setWantsKeyboardFocus(false);  // The host's keys may be playing notes.
  startTimerHz(10);
  for (size_t i = 0; i < parts_.size(); ++i) {
    auto& part = parts_[i];
    part.name = switches[i].first;
    part.attachment =
        std::make_unique<juce::ParameterAttachment>(*switches[i].second, [this, &part](float on) {
          part.on = on >= 0.5f;
          Describe();
        });
    part.attachment->sendInitialUpdate();
  }
}

std::unique_ptr<juce::AccessibilityHandler> Fold::createAccessibilityHandler() {
  class Handler final : public juce::AccessibilityHandler {
   public:
    explicit Handler(Fold& fold)
        : AccessibilityHandler(
              fold, juce::AccessibilityRole::button,
              juce::AccessibilityActions().addAction(juce::AccessibilityActionType::press,
                                                     [&fold] { fold.triggerClick(); })),
          fold_(fold) {}
    juce::AccessibleState getCurrentState() const override {
      const auto state = AccessibilityHandler::getCurrentState().withExpandable();
      return fold_.getToggleState() ? state.withExpanded() : state.withCollapsed();
    }

   private:
    const Fold& fold_;
  };
  return std::make_unique<Handler>(*this);
}

// For a screen reader, which can't see the lights.
void Fold::Describe() {
  juce::StringArray states;
  for (const auto& part : parts_) states.add(part.name + (part.on ? " on" : " off"));
  setTitle(title_ + ": " + states.joinIntoString(", "));
  repaint();
}

void Fold::paintButton(juce::Graphics& g, bool highlighted, bool) {
  const look::Theme& theme = look::ThemeOf(*this);
  auto row = getLocalBounds().reduced(2 * kPad, kPad);
  juce::Path arrow;
  arrow.addTriangle({-3.0f, -4.5f}, {4.0f, 0.0f}, {-3.0f, 4.5f});
  if (getToggleState())
    arrow.applyTransform(juce::AffineTransform::rotation(juce::MathConstants<float>::halfPi));
  g.setColour(highlighted ? theme.ink : theme.muted);
  g.fillPath(arrow, juce::AffineTransform::translation(
                        row.removeFromLeft(2 * kGrid).toFloat().getCentre()));
  const auto write = [&](const juce::String& text, juce::Colour colour) {
    const int width = juce::roundToInt(
        std::ceil(juce::GlyphArrangement::getStringWidth(juce::Font(look::Type()), text)));
    DrawText(g, theme, text, colour, row.removeFromLeft(width), juce::Justification::centredLeft);
  };
  row.removeFromLeft(kGrid / 2);
  write(title_, highlighted ? theme.ink : theme.muted);
  for (const auto& part : parts_) {
    row.removeFromLeft(3 * kGrid);
    const auto light =
        row.removeFromLeft(kGrid).withSizeKeepingCentre(kGrid, kGrid).toFloat().reduced(0.75f);
    g.setColour(part.on ? theme.blue : theme.muted);
    if (part.on) {
      g.fillEllipse(light);
    } else {
      g.drawEllipse(light, 1.5f);
    }
    row.removeFromLeft(kGrid / 2);
    write(part.name, part.on ? theme.ink : theme.muted);
  }
}

Section::Section(const juce::String& title, std::unique_ptr<SourceHandle> handle,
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
    handle_->setTopLeftPosition(kPad, kPad);
  }
}

void Section::AddKeys(std::vector<std::unique_ptr<Key>> keys) {
  keys_ = std::move(keys);
  for (auto& key : keys_) addAndMakeVisible(*key);
  resized();
}

void Section::AddHandles(std::vector<std::unique_ptr<SourceHandle>> handles) {
  handles_ = std::move(handles);
  int width = getWidth(), y = kPad + kTextRow + 2 * kGrid;
  for (auto& handle : handles_) {
    addAndMakeVisible(*handle);
    handle->setTopLeftPosition(kPad, y);
    y += handle->getHeight() + 2 * kGrid;
    width = std::max(width, handle->getWidth() + 2 * kPad);
  }
  setSize(width, getHeight());
}

void Section::resized() {
  int x = getWidth() - 3 * kGrid - 4 * kGrid * static_cast<int>(keys_.size());
  for (auto& key : keys_) {
    key->setBounds(x, 0, 4 * kGrid, kPad + kTextRow);
    x += key->getWidth();
  }
}

void Section::Widen(int width) {
  const int spare = (width - getWidth()) / kGrid;
  const int count = static_cast<int>(controls_.size());
  for (int i = 0; i < count; ++i) {
    auto& control = *controls_[static_cast<size_t>(i)];
    control.setTopLeftPosition(control.getX() + spare * i / count * kGrid, control.getY());
  }
  setSize(width, getHeight());
}

void Section::paint(juce::Graphics& g) {
  const look::Theme& theme = look::ThemeOf(*this);
  if (handle_ != nullptr) return;
  auto row = getLocalBounds().reduced(2 * kPad, kPad).removeFromTop(kTextRow);
  if (!dot.isTransparent()) {
    g.setColour(dot);
    g.fillEllipse(row.removeFromLeft(kGrid).withSizeKeepingCentre(kGrid, kGrid).toFloat());
    row.removeFromLeft(kGrid / 2);
  }
  DrawText(g, theme, title_, theme.muted, row, juce::Justification::centredLeft);
}

}  // namespace audio
