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
    case Kind::kSend:
      return {Mix::kQuietest, Mix::kLoudest, 0.1, VolumeText};
    case Kind::kPan:
      return {-1.0, 1.0, 0.01, PanText};
    case Kind::kParameter:
    case Kind::kNothing:
      break;
  }
  return {0.0, 1.0, 0.001, PartText};
}

// Where it is without a curve, if the song says.
std::optional<double> Rests(const project::Project& song, int track, const Target& target) {
  const auto* const mix = project::MixOf(song, track);
  const auto* const send = project::SendOf(song, track, target.bus);
  if (target.kind == Kind::kVolume && mix) return mix->volume;
  if (target.kind == Kind::kPan && mix) return mix->pan;
  if (target.kind == Kind::kSend && send) return send->level;
  return {};
}

int IdOf(const project::Project& song, size_t row) {
  return row < song.tracks.size() ? song.tracks[row].id : engine::kMix;
}

}  // namespace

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
  const auto target = found == lanes_.end() ? Target() : found->second.target;
  if (target.kind == Kind::kParameter) {
    const auto* const now = project::PluginOf(song, target.plugin);
    if (now && now->SameAs(found->second.plugin)) return target;
  }
  const auto* const its = project::Find(song, track);
  if (its != nullptr && its->mover) return {Kind::kNothing};
  const bool gone = target.kind == Kind::kParameter ||
                    (target.kind == Kind::kSend && !project::SendOf(song, track, target.bus));
  return gone ? Target() : target;
}

int Rows::TopOf(const project::Project& song, size_t row) const {
  int top = 0;
  for (size_t i = 0; i < std::min(row, song.tracks.size() + 1); ++i) top += HeightOf(IdOf(song, i));
  return top;
}

int Rows::TopOfTrack(const project::Project& song, int track) const {
  const auto found = std::ranges::find(song.tracks, track, &project::Track::id);
  return TopOf(song, static_cast<size_t>(found - song.tracks.begin()));
}

size_t Rows::At(const project::Project& song, int y) const {
  size_t row = 0;
  for (; row <= song.tracks.size(); ++row) {
    const int height = HeightOf(IdOf(song, row));
    if (y < height) return row;
    y -= height;
  }
  return row + static_cast<size_t>(y / kHeight);
}

void Rows::Touch(const project::Project& song, int plugin, const std::string& parameter) {
  const Target target{Kind::kParameter, plugin, parameter};
  for (const auto& [track, lane] : lanes_) {
    const auto* const its = project::Find(song, track);
    const auto* const effects = project::EffectsOf(song, track);
    const bool has = (its && its->instrument && track == plugin) ||
                     (effects && std::ranges::count(*effects, plugin, &project::Effect::id) > 0);
    if (has && Shown(song, track) != target) return Open(song, track, target);
  }
}

juce::PopupMenu LaneMenu(Session& session, Rows& rows, int id) {
  juce::PopupMenu menu;
  const auto* const track = project::Find(session.song(), id);
  const auto* const effects = project::EffectsOf(session.song(), id);
  if (effects == nullptr) return menu;
  const auto shown = rows.Shown(session.song(), id);
  const auto add = [&](juce::PopupMenu& to, const Target& target, const juce::String& name) {
    const auto dot = " " + juce::String::charToString(0x2022);
    const bool moves = !CurveOf(session.song(), id, target).empty() ||
                       !SignalsTo(session.song(), id, target).empty();
    to.addItem(name + (moves ? dot : juce::String()), true, target == shown,
               [&session, &rows, id, target] { rows.Open(session.song(), id, target); });
  };
  if (track == nullptr || !track->mover) {
    add(menu, {Kind::kVolume}, "Volume");
    add(menu, {Kind::kPan}, "Pan");
  }
  if (track != nullptr)
    for (const auto& send : track->sends) {
      const Target target{.kind = Kind::kSend, .bus = send.to};
      add(menu, target, NameOf(session, target).name);
    }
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
  if (track != nullptr && track->instrument) add_plugin(id, *track->instrument);
  for (const auto& effect : *effects) add_plugin(effect.id, effect.plugin);
  if (shown.kind == Kind::kNothing) return menu;
  menu.addSeparator();
  if (shown.kind != Kind::kSend)
    menu.addSubMenu("Modulation", MovedByMenu(session, id, shown), true, nullptr,
                    !SignalsTo(session.song(), id, shown).empty());
  const bool all = shown.kind == Kind::kParameter && !SignalsTo(session.song(), id, shown).empty();
  menu.addItem(all ? "Clear Automation and Modulation" : "Clear Automation",
               !CurveOf(session.song(), id, shown).empty(), false, [&session, id, shown, all] {
                 session.Edit("Clear " + NameOf(session, shown).name +
                                  (all ? " Automation and Modulation" : " Automation"),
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
  if (track == nullptr && track_ != engine::kMix) return;
  const auto target = rows_.Shown(session_.song(), track_);
  const auto& curve = CurveOf(session_.song(), track_, target);
  if (target != target_ || curve != curve_) {
    target_ = target;
    curve_ = curve;
    chosen_ = {};
    drag_ = {};
  }
  setTitle((track ? track->name : "Master") + ": " + NameOf(session_, target_).name);
  const auto by = MovedBy(session_, track_, target_);
  setDescription(by.isEmpty() ? by : "Modulated by " + by);
  repaint();
}

void Lane::Unchoose() {
  if (std::exchange(chosen_, {})) repaint();
}

void Lane::Delete() {
  if (!chosen_ || drag_) return;
  Change("Delete Point", curve_[*std::exchange(chosen_, {})], {});
  repaint();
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
    if (!now && curve.size() == 1 && target.kind == Kind::kParameter &&
        !SignalsTo(song, id, target).empty())
      return;  // Or nothing would move it any more.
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
  if (target_.kind == Kind::kNothing) return;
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
    Change(was ? "Move Point" : "Add Point", was, curve_[*chosen_], drag->from);
  }
  repaint();
}

void Lane::paint(juce::Graphics& g) {
  const auto& theme = look::ThemeOf(*this);
  g.fillAll(theme.well.withAlpha(0.5f));
  g.setColour(theme.edge.withAlpha(0.5f));
  g.fillRect(getLocalBounds().withTop(getHeight() - 1));
  g.setFont(look::Type());
  g.setColour(theme.muted);
  g.drawText(getDescription(), getLocalBounds().reduced(kGrid), juce::Justification::topRight,
             true);
  if (target_.kind == Kind::kNothing) return;
  const auto& points = curve();
  if (points.empty()) {
    // As loud as its fader has it, and where.
    g.setColour(theme.muted.withAlpha(0.5f));
    if (const auto rests = Rests(session_.song(), track_, target_))
      g.fillRect(0, YOf(*rests), getWidth(), 1);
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
