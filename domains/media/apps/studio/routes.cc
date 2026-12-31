#include "domains/media/apps/studio/routes.h"

#include <algorithm>
#include <cmath>

#include "domains/media/libs/project/project.h"

namespace studio {
namespace {

juce::String LevelText(double level) {
  if (level <= engine::Mix::kQuietest) return "silent";
  return juce::String(level, std::abs(level - std::round(level)) < 0.05 ? 0 : 1) + " dB";
}

const juce::String& NameOf(const Session& session, int track) {
  return project::Find(session.song(), track)->name;
}

}  // namespace

juce::String RoutesOf(const Session& session) {
  const auto* const track = project::Find(session.song(), session.track());
  if (track == nullptr) return {};
  const auto sends = track->sends.size();
  return "To " + (track->out == 0 ? juce::String("the mix") : NameOf(session, track->out)) +
         (sends == 0 ? juce::String()
                     : ", " + juce::String(sends) + (sends == 1 ? " send" : " sends"));
}

juce::PopupMenu RoutesMenu(Session& session) {
  juce::PopupMenu menu;
  const auto* const track = project::Find(session.song(), session.track());
  if (track == nullptr) return menu;
  const auto buses = session.BusesFor(track->id);
  menu.addSectionHeader(track->name + " goes to");
  menu.addItem("The mix", true, track->out == 0, [&session] { session.SetOut(0); });
  for (const int bus : buses)
    menu.addItem(NameOf(session, bus), true, track->out == bus,
                 [&session, bus] { session.SetOut(bus); });
  menu.addItem("New bus", [&session] { session.AddBus(Session::Feed::kOut); });
  menu.addSectionHeader("It also sends to");
  for (const int bus : buses) {
    if (bus == track->out) continue;
    const auto send = std::ranges::find(track->sends, bus, &project::Send::to);
    const bool sends = send != track->sends.end();
    juce::PopupMenu levels;
    levels.addItem("Off", true, !sends, [&session, bus] { session.SetSend(bus, {}); });
    for (const double level : {0.0, -3.0, -6.0, -9.0, Session::kFirstSend, -18.0, -24.0, -36.0})
      levels.addItem(LevelText(level), true, sends && send->level == level,
                     [&session, bus, level] { session.SetSend(bus, level); });
    menu.addSubMenu(NameOf(session, bus) + (sends ? ", " + LevelText(send->level) : juce::String()),
                    levels, true, nullptr, sends);
  }
  menu.addItem("New bus for it", [&session] { session.AddBus(Session::Feed::kSend); });
  return menu;
}

}  // namespace studio
