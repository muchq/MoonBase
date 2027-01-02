#include "domains/media/apps/studio/controls.h"

#include <algorithm>
#include <cmath>
#include <tuple>
#include <utility>

#include "domains/media/apps/studio/field.h"

namespace studio {

namespace look = audio::look;
using engine::Mix;
using look::kGrid;

namespace {

constexpr double kMiddle = -12.0;  // Decibels, half of the way along.

}  // namespace

audio::Sketch Drawn(std::function<void(juce::Path&, juce::Rectangle<float>)> shape, float line) {
  return [shape = std::move(shape), line](juce::Graphics& g, juce::Rectangle<int> area) {
    juce::Path path;
    shape(path, area.toFloat().withSizeKeepingCentre(kPicture, kPicture));
    if (line > 0.0f)
      g.strokePath(path, juce::PathStrokeType(line, juce::PathStrokeType::curved,
                                              juce::PathStrokeType::rounded));
    else
      g.fillPath(path);
  };
}

Switch::Switch(const juce::String& id, const juce::String& title, std::function<void()> action,
               bool whole)
    : LeftOnly(title), whole_(whole) {
  setComponentID(id);
  setToggleable(true);
  setWantsKeyboardFocus(false);
  setTooltip(title);
  onClick = std::move(action);
}

void Switch::paintButton(juce::Graphics& g, bool highlighted, bool pressed) {
  const auto& theme = look::ThemeOf(*this);
  const bool on = getToggleState();
  g.setColour(on ? theme.blue : pressed ? theme.key_down : theme.key);
  g.fillRoundedRectangle(getLocalBounds().toFloat(), 3.0f);
  g.setFont(look::Type(look::kSmall));
  g.setColour(on ? theme.name : highlighted ? theme.ink : theme.muted);
  g.drawText(whole_ ? getButtonText() : getButtonText().substring(0, 1), getLocalBounds(),
             juce::Justification::centred, false);
}

Choice::Choice(const juce::String& id, const juce::String& what, std::function<void(Choice&)> open)
    : LeftOnly(what) {
  setComponentID(id);
  setWantsKeyboardFocus(false);
  onClick = [this, open = std::move(open)] { open(*this); };
}

void Choice::Show(const Name& name) {
  setTitle(getButtonText() + ": " + (name.plugin.isEmpty() ? "" : name.plugin + " ") + name.name);
  setTooltip(getTitle());  // As there may be no room for all of it.
  if (std::exchange(shown_, name) != name) repaint();
}

void Choice::paintButton(juce::Graphics& g, bool highlighted, bool pressed) {
  const auto& theme = look::ThemeOf(*this);
  g.setColour(pressed ? theme.key_down : theme.key);
  g.fillRoundedRectangle(getLocalBounds().toFloat(), 3.0f);
  auto area = getLocalBounds().reduced(kGrid, 0);
  juce::Path arrow;
  const auto at = area.removeFromRight(kGrid).toFloat().withSizeKeepingCentre(8.0f, 5.0f);
  arrow.addTriangle(at.getTopLeft(), at.getTopRight(), {at.getCentreX(), at.getBottom()});
  g.setColour(highlighted ? theme.ink : theme.muted);
  g.fillPath(arrow);
  area.removeFromRight(kGrid / 2);
  g.setFont(look::Type(look::kSmall));
  if (shown_.plugin.isNotEmpty()) {
    area.reduce(0, kGrid / 2);
    g.setColour(theme.muted);
    g.drawText(shown_.plugin, area.removeFromBottom(area.getHeight() / 2),
               juce::Justification::centredLeft, true);
  }
  g.setColour(theme.ink);
  g.drawText(shown_.name, area, juce::Justification::centredLeft, true);
}

NameField::NameField(Session& session, int track) {
  setComponentID("name");
  setFont(look::Type(look::kSmall));
  setBorderSize({0, 0, 0, 0});
  onEditorShow = [this] { Settle(*getCurrentTextEditor(), *this); };
  onEditorHide = [this] { setVisible(false); };
  onTextChange = [this, &session, track] {
    session.Rename(track, getText());
    if (const auto* const now = project::Find(session.song(), track)) Refresh(now->name);
  };
  setVisible(false);
}

void NameField::Open() {
  setVisible(true);
  showEditor();
}

void NameField::Refresh(const juce::String& name) {
  if (!isBeingEdited()) setText(name, juce::dontSendNotification);  // Or that would be lost.
}

Turned::Turned(const juce::String& id, const juce::String& title, SliderStyle style,
               juce::Range<double> range, double step, juce::String (*text)(double),
               juce::Component& shows)
    : LeftOnly(style, NoTextBox) {
  setComponentID(id);
  setTitle(title);
  setTooltip(title);
  setRange(range, step);
  setSliderSnapsToMousePosition(false);
  setScrollWheelEnabled(false);  // That is for the tracks.
  setWantsKeyboardFocus(false);
  setPopupDisplayEnabled(true, false, &shows);
  textFromValueFunction = text;
}

void Turned::Follow(const engine::Curve& curve, double tick, double set) {
  if (isEnabled() != curve.empty()) setEnabled(curve.empty());
  if (dragged() && isEnabled()) return;
  setValue(curve.empty() ? set : engine::ValueAt(curve, tick), juce::dontSendNotification);
}

void Turned::stoppedDragging() {
  const auto from = std::exchange(from_, {});
  if (isEnabled() && from != getValue()) on_moved();  // Or a curve has it now.
}

Fader::Fader(const juce::String& id, const juce::String& title, SliderStyle style,
             juce::Range<double> range, double step, juce::String (*text)(double),
             juce::Component& shows)
    : Turned(id, title, style, range, step, text, shows), light_(range.getStart()) {
  setDoubleClickReturnValue(true, 0.0);
}

void Fader::Light(double to) {
  if (At(std::exchange(light_, to)) != At(to)) repaint();
}

std::vector<std::pair<int, int>> Fader::Marks() const {
  std::vector<std::pair<int, int>> marks;
  // Those that matter most come first.
  for (const int mark : {0, -12, 6, -24, -6, -48, -36, -18}) {
    const int at = At(mark);
    if (std::ranges::none_of(
            marks, [&](const auto& each) { return std::abs(each.second - at) < 2 * kGrid; }))
      marks.emplace_back(mark, at);
  }
  return marks;
}

void Fader::resized() {
  Slider::resized();
  // So that the thumb stays under the mouse.
  setMouseDragSensitivity(std::max(1, std::abs(At(getMaximum()) - At(getMinimum()))));
}

void Fader::paint(juce::Graphics& g) {
  const auto& theme = look::ThemeOf(*this);
  const bool up = isVertical();
  const auto all = getLocalBounds();
  // Its groove, and what the thumb is across it.
  const auto area = up ? all.withSizeKeepingCentre(6, all.getHeight())
                       : all.withSizeKeepingCentre(all.getWidth(), 4);
  // Across it, from one place along it to another.
  const auto between = [&](juce::Rectangle<int> of, int from, int to) {
    return up ? of.withY(std::min(from, to)).withHeight(std::abs(to - from))
              : of.withX(std::min(from, to)).withWidth(std::abs(to - from));
  };
  g.setColour(theme.well);
  g.fillRoundedRectangle(area.toFloat(), 2.0f);
  // As loud as that is: fine, nearly too loud, and too loud.
  for (const auto& [from, until, colour] :
       {std::tuple(getMinimum(), -6.0, theme.caps[2]), std::tuple(-6.0, 0.0, theme.caps[1]),
        std::tuple(0.0, getMaximum(), theme.caps[0])}) {
    if (light_ <= from) break;
    g.setColour(colour);
    g.fillRect(between(area, At(from), At(std::min(light_, until))));
  }
  const int rest = At(getDoubleClickReturnValue()), now = At(getValue());
  g.setColour(theme.muted);
  g.fillRect(between(all.reduced(up ? 4 : 0, up ? 0 : 4), rest, rest + 1));
  const int thick = up ? 5 : 3;
  const auto thumb = between(up ? all : all.reduced(0, 2), now - thick, now + thick).toFloat();
  g.setColour(theme.edge);
  g.fillRoundedRectangle(thumb.expanded(1.0f), 3.0f);
  g.setColour(isEnabled() ? theme.muted.brighter(isMouseOverOrDragging() ? 0.5f : 0.2f)
                          : theme.muted.interpolatedWith(theme.well, 0.3f));
  g.fillRoundedRectangle(thumb, 2.0f);
  g.setColour(theme.edge);
  g.fillRect(between(up ? all.reduced(2, 0) : all.reduced(0, 4), now, now + 1));
}

SendKnob::SendKnob(Session& session, int track, int bus, juce::Component& shows)
    : Turned("send " + juce::String(bus), "Send", RotaryVerticalDrag,
             {Mix::kQuietest, Mix::kLoudest}, 0.1, VolumeText, shows),
      session_(session),
      track_(track),
      bus_(bus) {
  setSkewFactorFromMidPoint(kMiddle);
  setDoubleClickReturnValue(true, Mix::kQuietest);
  on_moved = [this] {
    const double level = getValue();
    session_.SetSend(track_, bus_, level > Mix::kQuietest ? std::optional(level) : std::nullopt);
  };
  onValueChange = [this] { session_.TrySend(track_, bus_, getValue()); };
  onDragEnd = [this] { session_.StopTrying(); };
  Refresh();
}

// Or what it was dragged to would go on without it.
SendKnob::~SendKnob() {
  if (dragged()) session_.StopTrying();
}

juce::String SendKnob::getTooltip() {
  return getTitle() + ": " + (isEnabled() ? getTextFromValue(getValue()) : "automated");
}

void SendKnob::Refresh() {
  if (const auto* const bus = project::Find(session_.song(), bus_);
      bus != nullptr && std::exchange(name_, bus->name) != bus->name) {
    setTitle("Send to " + name_);
    repaint();
  }
  Follow();
}

void SendKnob::Follow() {
  const auto* const track = project::Find(session_.song(), track_);
  if (track == nullptr) return;
  const auto send = std::ranges::find(track->sends, bus_, &project::Send::to);
  if (send == track->sends.end())
    Turned::Follow({}, 0, Mix::kQuietest);
  else
    Turned::Follow(send->curve, session_.engine().position(), send->level);
}

void SendKnob::mouseDown(const juce::MouseEvent& event) {
  event.mods.isPopupMenu() ? on_menu() : Turned::mouseDown(event);
}

void SendKnob::paint(juce::Graphics& g) {
  const auto& theme = look::ThemeOf(*this);
  auto area = getLocalBounds();
  const auto dial = area.removeFromLeft(getHeight()).toFloat();
  const auto travel = getRotaryParameters();
  const auto at = static_cast<float>(valueToProportionOfLength(getValue()));
  const bool sends = getValue() > Mix::kQuietest;
  look::DrawArc(g, dial, 0.0f, travel, 0.0f, 1.0f, theme.track, false);
  if (sends)
    look::DrawArc(g, dial, 0.0f, travel, 0.0f, at, isEnabled() ? theme.blue : theme.muted, false);
  const float angle = juce::jmap(at, travel.startAngleRadians, travel.endAngleRadians);
  const float reach = dial.getWidth() / 2.0f - look::kStroke;
  g.setColour(sends ? theme.ink : theme.muted.withAlpha(0.6f));
  g.drawLine({dial.getCentre().getPointOnCircumference(reach * 0.2f, angle),
              dial.getCentre().getPointOnCircumference(reach * 0.7f, angle)},
             2.0f);
  g.setFont(look::Type(look::kSmall));
  g.drawText(name_, area.withTrimmedLeft(kGrid / 2), juce::Justification::centredLeft, true);
}

MixControls::MixControls(Session& its_session, int its_track, juce::Slider::SliderStyle style,
                         juce::Component& shows)
    : session(its_session),
      track(its_track),
      mute("mute", "Mute",
           [this] {
             const auto* const now = project::Find(session.song(), track);
             if (now == nullptr) return;
             session.Edit((now->mix.mute ? "Unmute " : "Mute ") + now->name,
                          [id = track, on = !now->mix.mute](auto& song) {
                            if (auto* const each = project::Find(song, id)) each->mix.mute = on;
                          });
           }),
      solo("solo", "Solo", [this] { session.Solo(track, !session.soloed(track)); }),
      volume("volume", "Volume", style, {Mix::kQuietest, Mix::kLoudest}, 0.1, VolumeText, shows),
      pan("pan", "Pan", juce::Slider::LinearHorizontal, {-1.0, 1.0}, 0.01, PanText, shows) {
  volume.setSkewFactorFromMidPoint(kMiddle);
  Connect(volume, &Mix::volume, "Volume");
  Connect(pan, &Mix::pan, "Pan");
}

MixControls::~MixControls() {
  if (volume.dragged() || pan.dragged()) session.StopTrying();
}

void MixControls::Refresh() {
  const auto* const of = project::Find(session.song(), track);
  const bool heard = of == nullptr || !of->mover;
  mute.setVisible(of != nullptr && heard);
  solo.setVisible(of != nullptr && heard);
  volume.setVisible(heard);
  pan.setVisible(heard);
  mute.setToggleState(of != nullptr && of->mix.mute, juce::dontSendNotification);
  solo.setToggleState(session.soloed(track), juce::dontSendNotification);
  Follow();
}

void MixControls::Follow() {
  const auto* const mix = project::MixOf(session.song(), track);
  if (mix == nullptr) return;
  const auto& curves = *project::MixCurvesOf(session.song(), track);
  const double at = session.engine().position();
  volume.Follow(curves.volume, at, mix->volume);
  pan.Follow(curves.pan, at, mix->pan);
}

void MixControls::Connect(Fader& fader, double Mix::* part, const juce::String& what) {
  fader.on_moved = [this, &fader, part, what] {
    session.Edit("Change " + what, [id = track, part, to = fader.getValue()](auto& song) {
      if (auto* const mix = project::MixOf(song, id)) mix->*part = to;
    });
  };
  fader.onValueChange = [this, &fader, part] {
    const auto* const now = project::MixOf(session.song(), track);
    if (now == nullptr) return;
    auto mix = *now;
    mix.*part = fader.getValue();
    session.TryMix(track, mix);
  };
  fader.onDragEnd = [this] { session.StopTrying(); };
}

}  // namespace studio
