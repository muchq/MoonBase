#include "domains/media/apps/studio/lane.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include "domains/media/libs/engine/mix.h"
#include "domains/media/libs/project/project.h"

namespace studio {
namespace {

namespace look = audio::look;
using engine::Curve;
using engine::Mix;
using engine::Point;
using look::kGrid;
using Kind = Target::Kind;

constexpr int kEdge = kGrid / 2;  // Above the greatest value, and below the least.

struct Scale {
  double least, most, step;
  juce::String (*text)(double);

  float Round(double value) const {
    return static_cast<float>(std::clamp(std::round(value / step) * step, least, most));
  }
};

juce::String PartText(double part) { return juce::String(100 * part, 1) + "%"; }

Scale ScaleOf(const Target& target) {
  switch (target.kind) {
    case Kind::kVolume:
      return {Mix::kQuietest, Mix::kLoudest, 0.1, VolumeText};
    case Kind::kPan:
      return {-1.0, 1.0, 0.01, PanText};
    case Kind::kParameter:
      break;
  }
  return {0.0, 1.0, 0.001, PartText};
}

// What the plug-in lets a curve move, if it is loaded.
std::vector<engine::Parameter> OfferedBy(const Session& session, int plugin) {
  const auto& all = session.engine().tracks();
  const auto found = all.find(plugin);
  return found == all.end() ? std::vector<engine::Parameter>() : found->second.parameters;
}

// Of a track or anything on it, by the ID of a plug-in there.
const engine::ParameterCurves* CurvesOf(const project::Track& track, int plugin) {
  if (track.instrument && plugin == track.id) return &track.curves.parameters;
  const auto effect = std::ranges::find(track.effects, plugin, &project::Effect::id);
  return effect == track.effects.end() ? nullptr : &effect->curves;
}

}  // namespace

juce::String VolumeText(double decibels) {
  if (decibels <= Mix::kQuietest) return "Silent";
  return (decibels > 0 ? "+" : "") + juce::String(decibels, 1) + " dB";
}

juce::String PanText(double pan) {
  const int percent = juce::roundToInt(100 * std::abs(pan));
  if (percent == 0) return "Centre";
  return juce::String(percent) + (pan < 0 ? "% left" : "% right");
}

const Curve& CurveOf(const project::Track& track, const Target& target) {
  static const Curve kNone;
  if (target.kind == Kind::kVolume) return track.curves.volume;
  if (target.kind == Kind::kPan) return track.curves.pan;
  const auto* const curves = CurvesOf(track, target.plugin);
  if (curves == nullptr) return kNone;
  const auto found = curves->find(target.parameter);
  return found == curves->end() ? kNone : found->second;
}

void SetCurve(project::Track& track, const Target& target, Curve curve) {
  if (target.kind == Kind::kVolume) {
    track.curves.volume = std::move(curve);
  } else if (target.kind == Kind::kPan) {
    track.curves.pan = std::move(curve);
  } else if (auto* const curves =
                 const_cast<engine::ParameterCurves*>(CurvesOf(track, target.plugin))) {
    if (curve.empty())
      curves->erase(target.parameter);
    else
      (*curves)[target.parameter] = std::move(curve);
  }
}

Name NameOf(const Session& session, const Target& target) {
  if (target.kind == Kind::kVolume) return {"Volume", {}};
  if (target.kind == Kind::kPan) return {"Pan", {}};
  const auto offered = OfferedBy(session, target.plugin);
  const auto found = std::ranges::find(offered, target.parameter, &engine::Parameter::id);
  const auto* const plugin = project::PluginOf(session.song(), target.plugin);
  return {juce::String(found == offered.end() ? target.parameter : found->name),
          plugin ? plugin->name : juce::String()};
}

void Rows::Open(int track, const Target& target) {
  lanes_[track] = target;
  on_change();
}

void Rows::Close(int track) {
  lanes_.erase(track);
  on_change();
}

Target Rows::Shown(const Session& session, const project::Track& track) const {
  const auto found = lanes_.find(track.id);
  if (found == lanes_.end()) return {};
  const auto& target = found->second;
  if (target.kind != Kind::kParameter || !CurveOf(track, target).empty()) return target;
  const auto offered = OfferedBy(session, target.plugin);
  const bool there =
      CurvesOf(track, target.plugin) != nullptr &&
      std::ranges::find(offered, target.parameter, &engine::Parameter::id) != offered.end();
  return there ? target : Target();
}

int Rows::TopOf(const project::Project& song, size_t row) const {
  int top = 0;
  for (size_t i = 0; i < std::min(row, song.tracks.size()); ++i) top += HeightOf(song.tracks[i].id);
  return top;
}

size_t Rows::At(const project::Project& song, int y) const {
  size_t row = 0;
  for (; row < song.tracks.size(); ++row) {
    const int height = HeightOf(song.tracks[row].id);
    if (y < height) return row;
    y -= height;
  }
  return row + static_cast<size_t>(y / kHeight);
}

juce::PopupMenu LaneMenu(Session& session, Rows& rows, int id) {
  juce::PopupMenu menu;
  const auto* const track = project::Find(session.song(), id);
  if (track == nullptr) return menu;
  const auto shown = rows.Shown(session, *track);
  const auto add = [&](juce::PopupMenu& to, const Target& target, const juce::String& name) {
    const auto dot = " " + juce::String::charToString(0x2022);
    to.addItem(name + (CurveOf(*track, target).empty() ? juce::String() : dot), true,
               target == shown, [&rows, id, target] { rows.Open(id, target); });
  };
  add(menu, {Kind::kVolume}, "Volume");
  add(menu, {Kind::kPan}, "Pan");
  const auto add_plugin = [&](int plugin, const juce::String& name) {
    auto offered = OfferedBy(session, plugin);
    for (const auto& [parameter, curve] : *CurvesOf(*track, plugin))
      if (std::ranges::find(offered, parameter, &engine::Parameter::id) == offered.end())
        offered.push_back({parameter, parameter});
    if (offered.empty()) return;
    juce::PopupMenu parameters;
    for (const auto& each : offered)
      add(parameters, {Kind::kParameter, plugin, each.id}, each.name);
    menu.addSubMenu(name, parameters, true, nullptr, shown.plugin == plugin);
  };
  if (track->instrument) add_plugin(id, track->instrument->name);
  for (const auto& effect : track->effects) add_plugin(effect.id, effect.plugin.name);
  menu.addSeparator();
  menu.addItem("Remove its curve", !CurveOf(*track, shown).empty(), false, [&session, id, shown] {
    session.Edit("removing the curve of " + NameOf(session, shown).name, [id, shown](auto& song) {
      if (auto* const each = project::Find(song, id)) SetCurve(*each, shown, {});
    });
  });
  return menu;
}

Lane::Lane(Session& session, const Rows& rows, const Ruler& ruler, int track)
    : session_(session), rows_(rows), ruler_(ruler), track_(track) {
  setComponentID("lane " + juce::String(track));
}

void Lane::Refresh() {
  const auto* const track = project::Find(session_.song(), track_);
  if (track == nullptr) return;
  const auto target = rows_.Shown(session_, *track);
  const auto& curve = CurveOf(*track, target);
  if (target != target_ || curve != curve_) {
    target_ = target;
    curve_ = curve;
    chosen_ = {};
    drag_ = {};
  }
  setTitle(NameOf(session_, target_).name + " of " + track->name);
  repaint();
}

void Lane::Unchoose() {
  if (std::exchange(chosen_, {})) repaint();
}

void Lane::Delete() {
  const auto point = std::exchange(chosen_, {});
  if (!point) return;
  auto curve = curve_;
  curve.erase(curve.begin() + static_cast<std::ptrdiff_t>(*point));
  Change("deleting a point", std::move(curve));
}

void Lane::Change(const juce::String& what, Curve to) {
  curve_ = to;  // So that the point stays chosen.
  session_.Edit(what, [id = track_, target = target_, to = std::move(to)](auto& song) {
    if (auto* const track = project::Find(song, id)) SetCurve(*track, target, to);
  });
}

int Lane::YOf(double value) const {
  const auto scale = ScaleOf(target_);
  const double part = (value - scale.least) / (scale.most - scale.least);
  return getHeight() - kEdge - juce::roundToInt(part * (getHeight() - 2 * kEdge));
}

juce::Point<int> Lane::PlaceOf(const Point& point) const {
  return {ruler_.XOf(static_cast<double>(point.at)) - ruler_.x, YOf(point.value)};
}

void Lane::mouseDown(const juce::MouseEvent& event) {
  drag_ = {};
  if (!event.mods.isLeftButtonDown() || event.mods.isPopupMenu()) return;
  on_choose();
  session_.Select(track_);
  const auto at = event.getPosition();
  std::optional<size_t> nearest;
  int distance = kReach + 1;
  for (size_t i = 0; i < curve_.size(); ++i)
    if (const int far = at.getDistanceFrom(PlaceOf(curve_[i])); far < distance)
      nearest = i, distance = far;
  auto curve = curve_;
  if (nearest) {
    const auto& point = curve[*nearest];
    drag_ = Drag{curve, point.at, point.value, at.y, false, false};
  } else {
    const double tick = std::max(0.0, ruler_.TickAt(at.x + ruler_.x));
    const auto snapped = event.mods.isAltDown()
                             ? engine::Tick{std::llround(tick)}
                             : Snap(engine::MeterMap(session_.song().meters), tick);
    const auto scale = ScaleOf(target_);
    const double value = scale.least + (scale.most - scale.least) * (getHeight() - kEdge - at.y) /
                                           (getHeight() - 2 * kEdge);
    const Point point{std::min(snapped, project::kLongest), scale.Round(value)};
    const auto after = std::ranges::upper_bound(curve, point.at, {}, &Point::at);
    nearest = static_cast<size_t>(after - curve.begin());
    curve.insert(after, point);
    drag_ = Drag{std::move(curve), point.at, value, at.y, true, true};
  }
  chosen_ = nearest;
  repaint();
}

void Lane::mouseDrag(const juce::MouseEvent& event) {
  if (!drag_ || !chosen_) return;
  auto& drag = *drag_;
  if (!drag.moves && event.getDistanceFromDragStart() < kShake) return;
  drag.moves = true;
  const auto scale = ScaleOf(target_);
  const double by = (scale.most - scale.least) * (std::exchange(drag.y, event.y) - event.y) /
                    (getHeight() - 2 * kEdge);
  drag.value += event.mods.isShiftDown() ? by / 10 : by;
  auto& point = drag.curve[*chosen_];
  point.value = scale.Round(drag.value);
  const double tick = std::max(
      0.0, static_cast<double>(drag.from) + event.getOffsetFromDragStart().x / ruler_.PerTick());
  const auto snapped = event.getOffsetFromDragStart().x == 0 ? drag.from
                       : event.mods.isAltDown()
                           ? engine::Tick{std::llround(tick)}
                           : Snap(engine::MeterMap(session_.song().meters), tick);
  point.at = std::clamp(
      snapped, *chosen_ == 0 ? engine::Tick{0} : drag.curve[*chosen_ - 1].at,
      *chosen_ + 1 == drag.curve.size() ? project::kLongest : drag.curve[*chosen_ + 1].at);
  repaint();
}

void Lane::mouseUp(const juce::MouseEvent&) {
  auto drag = std::exchange(drag_, {});
  if (drag && drag->curve != curve_)
    Change(drag->adds ? "adding a point" : "moving a point", std::move(drag->curve));
  repaint();
}

void Lane::paint(juce::Graphics& g) {
  const auto& theme = look::ThemeOf(*this);
  g.fillAll(theme.well.withAlpha(0.5f));
  g.setColour(theme.edge.withAlpha(0.5f));
  g.fillRect(getLocalBounds().withTop(getHeight() - 1));
  g.setFont(look::Type());
  const auto& points = curve();
  if (points.empty()) {
    // As loud as its fader has it, and where.
    const auto* const track = project::Find(session_.song(), track_);
    g.setColour(theme.muted.withAlpha(0.5f));
    if (track != nullptr && target_.kind != Kind::kParameter)
      g.fillRect(0, YOf(target_.kind == Kind::kVolume ? track->mix.volume : track->mix.pan),
                 getWidth(), 1);
    g.setColour(theme.muted);
    g.drawText("Click to add a point", getLocalBounds().reduced(kGrid),
               juce::Justification::bottomLeft, true);
    return;
  }

  // Only what shows, as there may be thousands.
  const auto shown = g.getClipBounds().expanded(kReach, 0);
  const double left = ruler_.TickAt(shown.getX() + ruler_.x),
               right = ruler_.TickAt(shown.getRight() + ruler_.x);
  const auto first = std::ranges::lower_bound(
      points, left, {}, [](const Point& each) { return static_cast<double>(each.at); });
  const auto last = std::find_if(
      first, points.end(), [&](const Point& each) { return static_cast<double>(each.at) > right; });
  juce::Path path;
  path.startNewSubPath(static_cast<float>(shown.getX()),
                       static_cast<float>(YOf(engine::ValueAt(points, left))));
  for (auto each = first; each != last; ++each) path.lineTo(PlaceOf(*each).toFloat());
  path.lineTo(static_cast<float>(shown.getRight()),
              static_cast<float>(YOf(engine::ValueAt(points, right))));
  g.setColour(theme.blue);
  g.strokePath(path, juce::PathStrokeType(2.0f));
  for (auto each = first; each != last; ++each) {
    const bool chosen = chosen_ == static_cast<size_t>(each - points.begin());
    g.setColour(chosen ? theme.ink : theme.blue);
    const float size = chosen ? 9.0f : 7.0f;
    g.fillEllipse(juce::Rectangle(size, size).withCentre(PlaceOf(*each).toFloat()));
  }
  if (!drag_ || !chosen_) return;
  const auto& point = points[*chosen_];
  const auto at = PlaceOf(point);
  // Beside it, on the side that has room.
  auto text = juce::Rectangle(10 * kGrid, 2 * kGrid).withCentre(at).withX(at.x + kGrid);
  const bool fits = text.getRight() <= getWidth();
  if (!fits) text.setX(at.x - kGrid - text.getWidth());
  g.setColour(theme.ink);
  g.drawText(ScaleOf(target_).text(point.value), text.constrainedWithin(getLocalBounds()),
             fits ? juce::Justification::centredLeft : juce::Justification::centredRight, false);
}

}  // namespace studio
