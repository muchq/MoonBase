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
using engine::Tick;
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
const std::vector<engine::Parameter>& OfferedBy(const Session& session, int plugin) {
  static const std::vector<engine::Parameter> kNone;
  const auto& all = session.engine().tracks();
  const auto found = all.find(plugin);
  return found == all.end() ? kNone : found->second.parameters;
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

const Curve& CurveOf(const project::Project& song, int track, const Target& target) {
  static const Curve kNone;
  if (target.kind == Kind::kParameter) {
    const auto* const plugin = project::PluginOf(song, target.plugin);
    if (plugin == nullptr) return kNone;
    const auto found = plugin->curves.find(target.parameter);
    return found == plugin->curves.end() ? kNone : found->second;
  }
  const auto* const found = project::Find(song, track);
  if (found == nullptr) return kNone;
  return target.kind == Kind::kVolume ? found->curves.volume : found->curves.pan;
}

void SetCurve(project::Project& song, int track, const Target& target, Curve curve) {
  if (target.kind == Kind::kParameter) {
    auto* const plugin = project::PluginOf(song, target.plugin);
    if (plugin == nullptr) return;
    if (curve.empty())
      plugin->curves.erase(target.parameter);
    else
      plugin->curves[target.parameter] = std::move(curve);
  } else if (auto* const found = project::Find(song, track)) {
    (target.kind == Kind::kVolume ? found->curves.volume : found->curves.pan) = std::move(curve);
  }
}

Name NameOf(const Session& session, const Target& target) {
  if (target.kind == Kind::kVolume) return {"Volume", {}};
  if (target.kind == Kind::kPan) return {"Pan", {}};
  const auto& offered = OfferedBy(session, target.plugin);
  const auto found = std::ranges::find(offered, target.parameter, &engine::Parameter::id);
  const auto* const plugin = project::PluginOf(session.song(), target.plugin);
  return {juce::String(found == offered.end() ? target.parameter : found->name),
          plugin ? plugin->name : juce::String()};
}

void Rows::Open(const project::Project& song, int track, const Target& target) {
  const auto* const plugin = project::PluginOf(song, target.plugin);
  lanes_[track] = {target, plugin ? *plugin : project::Plugin()};
  on_change();
}

void Rows::Close(int track) {
  lanes_.erase(track);
  on_change();
}

Target Rows::Shown(const project::Project& song, int track) const {
  const auto found = lanes_.find(track);
  if (found == lanes_.end()) return {};
  const auto& [target, plugin] = found->second;
  if (target.kind != Kind::kParameter) return target;
  const auto* const now = project::PluginOf(song, target.plugin);
  return now && now->SameAs(plugin) ? target : Target();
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
  const auto shown = rows.Shown(session.song(), id);
  const auto add = [&](juce::PopupMenu& to, const Target& target, const juce::String& name) {
    const auto dot = " " + juce::String::charToString(0x2022);
    to.addItem(name + (CurveOf(session.song(), id, target).empty() ? juce::String() : dot), true,
               target == shown,
               [&session, &rows, id, target] { rows.Open(session.song(), id, target); });
  };
  add(menu, {Kind::kVolume}, "Volume");
  add(menu, {Kind::kPan}, "Pan");
  const auto add_plugin = [&](int its, const project::Plugin& plugin) {
    auto offered = OfferedBy(session, its);
    for (const auto& [parameter, curve] : plugin.curves)
      if (std::ranges::find(offered, parameter, &engine::Parameter::id) == offered.end())
        offered.push_back({parameter, parameter});
    if (offered.empty()) return;
    juce::PopupMenu parameters;
    for (const auto& each : offered) add(parameters, {Kind::kParameter, its, each.id}, each.name);
    menu.addSubMenu(plugin.name, parameters, true, nullptr, shown.plugin == its);
  };
  if (track->instrument) add_plugin(id, *track->instrument);
  for (const auto& effect : track->effects) add_plugin(effect.id, effect.plugin);
  menu.addSeparator();
  menu.addItem("Remove its curve", !CurveOf(session.song(), id, shown).empty(), false,
               [&session, id, shown] {
                 session.Edit("removing the curve of " + NameOf(session, shown).name,
                              [id, shown](auto& song) { SetCurve(song, id, shown, {}); });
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
  const auto target = rows_.Shown(session_.song(), track_);
  const auto& curve = CurveOf(session_.song(), track_, target);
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
  if (!chosen_ || drag_) return;
  const auto point = curve_.begin() + static_cast<std::ptrdiff_t>(*std::exchange(chosen_, {}));
  const auto was = *point;
  curve_.erase(point);
  Change("deleting a point", was, {});
}

void Lane::Change(const juce::String& what, const std::optional<Point>& was,
                  const std::optional<Point>& now, Tick from) {
  // What the song has by then may have changed, and even be another instrument's.
  const auto* const found = project::PluginOf(session_.song(), target_.plugin);
  session_.Edit(what, [id = track_, target = target_, was, now, from,
                       plugin = found ? *found : project::Plugin()](auto& song) {
    if (target.kind == Kind::kParameter) {
      const auto* const there = project::PluginOf(song, target.plugin);
      if (there == nullptr || !there->SameAs(plugin)) return;
    }
    auto curve = CurveOf(song, id, target);
    const auto at = was ? std::ranges::find(curve, *was)
                        : std::ranges::upper_bound(curve, from, {}, &Point::at);
    if (was && at == curve.end()) return;
    if (!was)
      curve.insert(at, *now);
    else if (now)
      *at = *now;
    else
      curve.erase(at);
    std::ranges::stable_sort(curve, {}, &Point::at);  // If others have come between.
    SetCurve(song, id, target, std::move(curve));
  });
}

Tick Lane::TickOf(double tick, const juce::MouseEvent& event) const {
  tick = std::max(0.0, tick);
  return event.mods.isAltDown() ? Tick{std::llround(tick)}
                                : Snap(engine::MeterMap(session_.song().meters), tick);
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
  const auto at = event.getPosition();
  const int y = event.getScreenY();
  on_choose();
  session_.Select(track_);  // Which may scroll it.
  std::optional<size_t> nearest;
  int distance = kReach + 1;
  for (size_t i = 0; i < curve_.size(); ++i)
    if (const int far = at.getDistanceFrom(PlaceOf(curve_[i])); far < distance)
      nearest = i, distance = far;
  auto curve = curve_;
  if (nearest) {
    const auto& point = curve[*nearest];
    drag_ = Drag{curve, point.at, point.value, y, false, false};
  } else {
    const auto tick = TickOf(ruler_.TickAt(at.x + ruler_.x), event);
    const auto scale = ScaleOf(target_);
    const double value = scale.least + (scale.most - scale.least) * (getHeight() - kEdge - at.y) /
                                           (getHeight() - 2 * kEdge);
    const Point point{std::min(tick, project::kLongest), scale.Round(value)};
    const auto after = std::ranges::upper_bound(curve, point.at, {}, &Point::at);
    nearest = static_cast<size_t>(after - curve.begin());
    curve.insert(after, point);
    drag_ = Drag{std::move(curve), point.at, value, y, true, true};
  }
  chosen_ = nearest;
  repaint();
}

void Lane::mouseDrag(const juce::MouseEvent& event) {
  if (!drag_ || !chosen_) return;
  auto& drag = *drag_;
  if (!drag.moves && event.getDistanceFromDragStart() < kShake) return;
  drag.moves = true;
  const int y = event.getScreenY();
  const auto scale = ScaleOf(target_);
  const double by =
      (scale.most - scale.least) * (std::exchange(drag.y, y) - y) / (getHeight() - 2 * kEdge);
  drag.value += event.mods.isShiftDown() ? by / 10 : by;
  auto& point = drag.curve[*chosen_];
  point.value = scale.Round(drag.value);
  const int along = event.getOffsetFromDragStart().x;
  const auto tick = along == 0
                        ? drag.from
                        : TickOf(static_cast<double>(drag.from) + along / ruler_.PerTick(), event);
  point.at = std::clamp(
      tick, *chosen_ == 0 ? Tick{0} : drag.curve[*chosen_ - 1].at,
      *chosen_ + 1 == drag.curve.size() ? project::kLongest : drag.curve[*chosen_ + 1].at);
  repaint();
}

void Lane::mouseUp(const juce::MouseEvent&) {
  auto drag = std::exchange(drag_, {});
  if (drag && drag->curve != curve_) {
    const auto was = drag->adds ? std::nullopt : std::optional(curve_[*chosen_]);
    curve_ = std::move(drag->curve);  // So that the point stays chosen.
    Change(was ? "moving a point" : "adding a point", was, curve_[*chosen_], drag->from);
  }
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
