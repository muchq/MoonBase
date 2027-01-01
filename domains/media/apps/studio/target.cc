#include "domains/media/apps/studio/target.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numeric>
#include <utility>

#include "domains/media/libs/engine/mix.h"

namespace studio {

using engine::Curve;
using engine::Mix;
using engine::Signal;
using Kind = Target::Kind;
using To = Signal::To;

namespace {

// From the least that a volume can be to the most.
constexpr auto kDecibels = static_cast<float>(Mix::kLoudest - Mix::kQuietest);

To ToOf(Kind kind) {
  return kind == Kind::kVolume ? To::kVolume : kind == Kind::kPan ? To::kPan : To::kParameter;
}
Kind KindOf(To to) {
  return to == To::kVolume ? Kind::kVolume : to == To::kPan ? Kind::kPan : Kind::kParameter;
}

}  // namespace

juce::String OutputOf(const Session& session, int track, int channel) {
  const auto loaded = session.engine().tracks().find(track);
  const bool named =
      loaded != session.engine().tracks().end() && channel < std::ssize(loaded->second.outputs);
  return named ? juce::String(loaded->second.outputs[static_cast<size_t>(channel)])
               : juce::String(channel + 1);
}

namespace {

// With that of its track.
juce::String SourceOf(const Session& session, int track, int channel) {
  const auto* const found = project::Find(session.song(), track);
  return (found ? found->name : juce::String()) + " " + OutputOf(session, track, channel);
}

// Where a parameter is, if its plug-in has said so.
std::optional<float> PlaceOf(const Session& session, const Target& target) {
  const auto& offered = OfferedBy(session, target.plugin);
  const auto found = std::ranges::find(offered, target.parameter, &engine::Parameter::id);
  return found == offered.end() ? std::nullopt : std::optional(found->value);
}

// Whether something can begin to move it. A parameter needs a curve, if only to stay where it is.
bool CanMove(const Session& session, int track, const Target& target) {
  return target.kind != Kind::kParameter || !CurveOf(session.song(), track, target).empty() ||
         PlaceOf(session, target);
}

}  // namespace

const std::vector<engine::Parameter>& OfferedBy(const Session& session, int plugin) {
  static const std::vector<engine::Parameter> kNone;
  const auto& all = session.engine().tracks();
  const auto found = all.find(plugin);
  return found == all.end() ? kNone : found->second.parameters;
}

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
  if (target.kind == Kind::kNothing) return kNone;
  if (target.kind == Kind::kParameter) {
    const auto* const plugin = project::PluginOf(song, target.plugin);
    if (plugin == nullptr) return kNone;
    const auto found = plugin->curves.find(target.parameter);
    return found == plugin->curves.end() ? kNone : found->second;
  }
  if (target.kind == Kind::kSend) {
    const auto* const send = project::SendOf(song, track, target.bus);
    return send == nullptr ? kNone : send->curve;
  }
  const auto* const curves = project::MixCurvesOf(song, track);
  if (curves == nullptr) return kNone;
  return target.kind == Kind::kVolume ? curves->volume : curves->pan;
}

void SetCurve(project::Project& song, int track, const Target& target, Curve curve) {
  if (target.kind == Kind::kParameter) {
    auto* const plugin = project::PluginOf(song, target.plugin);
    if (plugin == nullptr) return;
    if (curve.empty()) {
      plugin->curves.erase(target.parameter);
      std::erase_if(plugin->signals,
                    [&](const auto& signal) { return signal.parameter == target.parameter; });
    } else {
      plugin->curves[target.parameter] = std::move(curve);
    }
  } else if (target.kind == Kind::kSend) {
    if (auto* const send = project::SendOf(song, track, target.bus)) send->curve = std::move(curve);
  } else if (auto* const curves = project::MixCurvesOf(song, track)) {
    (target.kind == Kind::kVolume ? curves->volume : curves->pan) = std::move(curve);
  }
}

Name NameOf(const Session& session, const Target& target) {
  if (target.kind == Kind::kVolume) return {"Volume", {}};
  if (target.kind == Kind::kPan) return {"Pan", {}};
  if (target.kind == Kind::kNothing) return {"Choose a knob", {}};
  if (target.kind == Kind::kSend) {
    const auto* const bus = project::Find(session.song(), target.bus);
    return {"Send to " + (bus ? bus->name : juce::String()), {}};
  }
  const auto& offered = OfferedBy(session, target.plugin);
  const auto found = std::ranges::find(offered, target.parameter, &engine::Parameter::id);
  const auto* const plugin = project::PluginOf(session.song(), target.plugin);
  return {juce::String(found == offered.end() ? target.parameter : found->name),
          plugin ? plugin->name : juce::String()};
}

juce::String DepthText(Kind kind, float depth) {
  const juce::String sign = depth > 0 ? "+" : "";
  if (kind == Kind::kVolume) return sign + juce::String(depth * kDecibels, 1) + " dB";
  if (kind == Kind::kPan) return PanText(depth * 2);
  return sign + juce::String(juce::roundToInt(100 * depth)) + "%";
}

std::vector<Signal> SignalsTo(const project::Project& song, int track, const Target& target) {
  const std::vector<Signal>* all = nullptr;
  if (target.kind == Kind::kSend || target.kind == Kind::kNothing) return {};
  if (target.kind == Kind::kParameter) {
    if (const auto* const plugin = project::PluginOf(song, target.plugin)) all = &plugin->signals;
  } else if (const auto* const curves = project::MixCurvesOf(song, track)) {
    all = &curves->signals;
  }
  std::vector<Signal> signals;
  if (all != nullptr)
    std::ranges::copy_if(*all, std::back_inserter(signals), [&](const auto& signal) {
      return signal.to == ToOf(target.kind) && signal.parameter == target.parameter;
    });
  return signals;
}

juce::String MovedBy(const Session& session, int track, const Target& target) {
  juce::StringArray by;
  for (const auto& signal : SignalsTo(session.song(), track, target))
    by.add(SourceOf(session, signal.from, signal.channel) + " " +
           DepthText(target.kind, signal.depth));
  return by.joinIntoString(", ");
}

void SetMovedBy(Session& session, int track, const Target& target, int from, int channel,
                float depth) {
  if (depth != 0.0f && !CanMove(session, track, target)) return;
  const auto* const now = project::PluginOf(session.song(), target.plugin);
  const auto set = [&session, track, target, songs = session.songs(),
                    signal = Signal{from, channel, ToOf(target.kind), target.parameter, depth},
                    last = now ? *now : project::Plugin()] {
    if (session.songs() != songs) return;
    const auto place = PlaceOf(session, target);
    session.Edit("changing what moves " + NameOf(session, target).name, [=](auto& song) {
      const auto before = song;
      if (target.kind != Kind::kParameter) {
        if (auto* const moved = project::MixCurvesOf(song, track))
          project::SetSignal(*moved, signal);
      } else if (auto* const plugin = project::PluginOf(song, target.plugin);
                 plugin != nullptr && plugin->SameAs(last)) {
        if (signal.depth != 0.0f && place)
          plugin->curves.try_emplace(target.parameter, Curve{{0, *place}});
        project::SetSignal(*plugin, signal);
      }
      if (project::Check(song).failed()) song = before;  // What moves it may be heard by now, say.
    });
  };
  // Its knob may have been turned since its value was last heard.
  if (depth != 0.0f && session.playing(target.plugin) &&
      CurveOf(session.song(), track, target).empty())
    return session.Fetch(set);
  set();
}

std::vector<int> OutputsInOrder(int channels, int main) {
  std::vector<int> order(static_cast<size_t>(channels));
  std::iota(order.begin(), order.end(), 0);
  std::rotate(order.begin(), order.begin() + std::clamp(main, 0, channels), order.end());
  return order;
}

juce::PopupMenu MovedByMenu(Session& session, int track, const Target& target) {
  juce::PopupMenu menu;
  if (!CanMove(session, track, target)) {
    menu.addItem("Its plug-in isn't here to say where it is", false, false, nullptr);
    return menu;
  }
  const auto now = SignalsTo(session.song(), track, target);
  for (const int from : session.HeardFrom(track)) {
    if (!project::Find(session.song(), from)->mover) continue;
    const auto loaded = session.engine().tracks().find(from);
    int channels =
        loaded == session.engine().tracks().end() ? 1 : std::ssize(loaded->second.outputs);
    for (const auto& signal : now)
      if (signal.from == from) channels = std::max(channels, signal.channel + 1);
    const int main = loaded == session.engine().tracks().end() ? 0 : loaded->second.main;
    for (const int channel : OutputsInOrder(channels, main)) {
      const auto there = std::ranges::find_if(now, [&](const auto& signal) {
        return signal.from == from && signal.channel == channel;
      });
      const bool moves = there != now.end();
      const float depth = moves ? there->depth : 0.0f;
      menu.addSubMenu(SourceOf(session, from, channel) +
                          (moves ? ", " + DepthText(target.kind, depth) : juce::String()),
                      DepthMenu(session, from, {track, target, channel, depth}), true, nullptr,
                      moves);
    }
  }
  if (menu.getNumItems() == 0)
    menu.addItem(std::ranges::any_of(session.song().tracks, &project::Track::mover)
                     ? "No other track has an output that can move it"
                     : "First have a track move others, in its \"To\" menu",
                 false, false, nullptr);
  return menu;
}

std::vector<Moved> MovedFrom(const project::Project& song, int track) {
  std::vector<Moved> all;
  const auto add = [&](int on, int plugin, const std::vector<Signal>& signals) {
    for (const auto& [from, channel, to, parameter, depth] : signals)
      if (from == track) all.push_back({on, {KindOf(to), plugin, parameter}, channel, depth});
  };
  for (const auto& each : song.tracks) {
    add(each.id, 0, each.curves.signals);
    if (each.instrument) add(each.id, each.id, each.instrument->signals);
    for (const auto& effect : each.effects) add(each.id, effect.id, effect.plugin.signals);
  }
  add(engine::kMix, 0, song.curves.signals);
  for (const auto& effect : song.effects) add(engine::kMix, effect.id, effect.plugin.signals);
  return all;
}

juce::PopupMenu DepthMenu(Session& session, int from, const Moved& moved) {
  const auto kind = moved.target.kind;
  std::vector<float> depths;
  if (kind == Kind::kVolume)
    for (const float decibels : {60.0f, 36.0f, 24.0f, 12.0f, 6.0f, 3.0f})
      depths.push_back(decibels / kDecibels);
  else if (kind == Kind::kPan)
    depths = {0.5f, 0.25f, 0.125f, 0.05f};
  else
    depths = {1.0f, 0.75f, 0.5f, 0.25f, 0.1f, 0.05f};
  for (size_t i = depths.size(); i-- > 0;) depths.push_back(-depths[i]);
  juce::PopupMenu menu;
  const auto add = [&](const juce::String& text, float depth) {
    menu.addItem(text, true, depth == moved.depth, [&session, from, moved, depth] {
      SetMovedBy(session, moved.track, moved.target, from, moved.channel, depth);
    });
  };
  add("Off", 0.0f);
  for (const float depth : depths) add(DepthText(kind, depth), depth);
  return menu;
}

}  // namespace studio
