#include "domains/media/apps/studio/routes.h"

#include <algorithm>
#include <cmath>

#include "domains/media/apps/studio/target.h"
#include "domains/media/libs/project/project.h"

namespace studio {
namespace {

juce::String LevelText(double level) {
  if (level <= engine::Mix::kQuietest) return "-inf dB";
  return juce::String(level, std::abs(level - std::round(level)) < 0.05 ? 0 : 1) + " dB";
}

const juce::String& NameOf(const Session& session, int track) {
  return project::Find(session.song(), track)->name;
}

juce::PopupMenu MoverMenu(Session& session, const project::Track& track) {
  juce::PopupMenu menu;
  menu.addSectionHeader("Targets");
  const auto all = MovedFrom(session.song(), track.id);
  for (const auto& moved : all) {
    const auto [name, plugin] = NameOf(session, moved.target);
    juce::StringArray where{moved.track == engine::kMix ? "Master" : NameOf(session, moved.track),
                            plugin, name};
    where.removeEmptyStrings();
    menu.addSubMenu(OutputOf(session, track.id, moved.channel) + " to " +
                        where.joinIntoString(" ") + ", " +
                        DepthText(moved.target.kind, moved.depth),
                    DepthMenu(session, track.id, moved));
  }
  if (all.empty())
    menu.addItem("No targets. Assign from an automation lane.", false, false, nullptr);
  menu.addSectionHeader("MIDI From");
  for (const auto& each : session.song().tracks) {
    if (each.bus || each.id == track.id) continue;
    const bool has = std::ranges::count(track.follows, each.id) > 0;
    menu.addItem(each.name, true, has, [&session, id = each.id, has] { session.Follow(id, !has); });
  }
  menu.addSeparator();
  menu.addItem("Use as Instrument", [&session] { session.SetMover(false); });
  return menu;
}

}  // namespace

juce::String RoutesOf(const Session& session) {
  const auto* const track = project::Find(session.song(), session.track());
  if (track == nullptr) return {};
  if (track->mover) {
    const auto things = MovedFrom(session.song(), track->id).size();
    return things == 0 ? juce::String("No targets")
                       : juce::String(things) + (things == 1 ? " target" : " targets");
  }
  const auto sends = track->sends.size();
  return "Out: " + (track->out == 0 ? juce::String("Master") : NameOf(session, track->out)) +
         (sends == 0 ? juce::String()
                     : ", " + juce::String(sends) + (sends == 1 ? " send" : " sends"));
}

juce::PopupMenu RoutesMenu(Session& session) {
  juce::PopupMenu menu;
  const auto* const track = project::Find(session.song(), session.track());
  if (track == nullptr) return menu;
  if (track->mover) return MoverMenu(session, *track);
  const auto buses = session.BusesFor(track->id);
  menu.addSectionHeader("Output");
  menu.addItem("Master", true, track->out == 0, [&session] { session.SetOut(0); });
  for (const int bus : buses)
    menu.addItem(NameOf(session, bus), true, track->out == bus,
                 [&session, bus] { session.SetOut(bus); });
  menu.addItem("New Bus", [&session] { session.AddBus(Session::Feed::kOut); });
  menu.addSectionHeader("Sends");
  for (const int bus : buses) {
    if (bus == track->out) continue;
    const auto send = std::ranges::find(track->sends, bus, &project::Send::to);
    const bool sends = send != track->sends.end();
    juce::PopupMenu levels;
    levels.addItem("Off", true, !sends, [&session, bus] { session.SetSend(bus, {}); });
    const bool curve = sends && !send->curve.empty();
    if (curve) levels.addItem("Automated", false, true, nullptr);
    for (const double level : {0.0, -3.0, -6.0, -9.0, Session::kFirstSend, -18.0, -24.0, -36.0})
      levels.addItem(LevelText(level), !curve, sends && !curve && send->level == level,
                     [&session, bus, level] { session.SetSend(bus, level); });
    menu.addSubMenu(NameOf(session, bus) + (curve   ? ", automated"
                                            : sends ? ", " + LevelText(send->level)
                                                    : juce::String()),
                    levels, true, nullptr, sends);
  }
  menu.addItem("Send to New Bus", [&session] { session.AddBus(Session::Feed::kSend); });
  if (track->instrument) {
    menu.addSeparator();
    menu.addItem("Use as Modulator", [&session] { session.SetMover(true); });
  }
  return menu;
}

}  // namespace studio
