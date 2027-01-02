#include "domains/media/apps/studio/routes.h"

#include <algorithm>
#include <functional>
#include <utility>

#include "domains/media/apps/studio/target.h"
#include "domains/media/libs/project/project.h"

namespace studio {
namespace {

const juce::String& NameOf(const Session& session, int track) {
  return project::Find(session.song(), track)->name;
}

// Does `action` to the track, which may go while its menu is open.
template <typename Action>
std::function<void()> With(Session& session, int track, Action action) {
  return [&session, track, action] {
    if (project::Find(session.song(), track) == nullptr) return;
    session.Select(track);
    action(session);
  };
}

}  // namespace

juce::String OutputOf(const Session& session, int id) {
  const auto* const track = project::Find(session.song(), id);
  return track == nullptr || track->out == 0 ? juce::String(kMain) : NameOf(session, track->out);
}

juce::PopupMenu OutputMenu(Session& session, int id) {
  juce::PopupMenu menu;
  const auto* const track = project::Find(session.song(), id);
  if (track == nullptr || track->mover) return menu;
  const auto add = [&](const juce::String& name, int bus) {
    menu.addItem(name, true, track->out == bus, [&session, id, bus] { session.SetOut(id, bus); });
  };
  add(kMain, 0);
  for (const int bus : session.BusesFor(id)) add(NameOf(session, bus), bus);
  menu.addSeparator();
  menu.addItem("New Bus", With(session, id, [](Session& now) { now.AddBus(Session::Feed::kOut); }));
  return menu;
}

juce::PopupMenu SendMenu(Session& session, int id, int bus) {
  juce::PopupMenu menu;
  const auto* const track = project::Find(session.song(), id);
  const auto* const to = project::Find(session.song(), bus);
  if (track == nullptr || to == nullptr) return menu;
  menu.addSectionHeader("Send to " + to->name);
  menu.addItem("Remove Send", std::ranges::count(track->sends, bus, &project::Send::to) > 0, false,
               [&session, id, bus] { session.SetSend(id, bus, {}); });
  return menu;
}

juce::String TargetsOf(const Session& session, int id) {
  const auto* const track = project::Find(session.song(), id);
  if (track == nullptr || !track->mover) return {};
  const auto things = MovedFrom(session.song(), id).size();
  return things == 0 ? juce::String("No targets")
                     : juce::String(things) + (things == 1 ? " target" : " targets");
}

juce::PopupMenu TargetsMenu(Session& session, int id) {
  juce::PopupMenu menu;
  const auto* const its = project::Find(session.song(), id);
  if (its == nullptr || !its->mover) return menu;
  const auto& track = *its;
  menu.addSectionHeader("Targets");
  const auto all = MovedFrom(session.song(), track.id);
  for (const auto& moved : all) {
    const auto [name, plugin] = NameOf(session, moved.target);
    juce::StringArray where{moved.track == engine::kMix ? kMain : NameOf(session, moved.track),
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
    if (each.bus || each.audio || each.id == track.id) continue;
    const bool has = std::ranges::count(track.follows, each.id) > 0;
    menu.addItem(each.name, true, has, With(session, id, [from = each.id, has](Session& now) {
                   now.Follow(from, !has);
                 }));
  }
  menu.addSeparator();
  menu.addItem("Use as Instrument", With(session, id, [](Session& now) { now.SetMover(false); }));
  return menu;
}

void AddTracks(juce::PopupMenu& menu, Session& session) {
  menu.addItem("Add MIDI Track", [&session] { session.AddTrack(); });
  menu.addItem("Add Audio Track", [&session] { session.AddAudioTrack(); });
  menu.addItem("Add Bus", [&session] { session.AddBus(); });
}

juce::PopupMenu TrackMenu(Session& session, int id, std::function<void()> rename) {
  juce::PopupMenu menu;
  const auto* const track = project::Find(session.song(), id);
  if (track == nullptr) {
    AddTracks(menu, session);
    return menu;
  }
  menu.addItem("Rename...", std::move(rename));
  if (!track->mover) {
    menu.addSubMenu("Output", OutputMenu(session, id));
    menu.addItem("Group into New Bus",
                 With(session, id, [](Session& now) { now.AddBus(Session::Feed::kOut); }));
    menu.addItem("Send to New Bus",
                 With(session, id, [](Session& now) { now.AddBus(Session::Feed::kSend); }));
  }
  if (track->instrument)
    menu.addItem("Use as Modulator", true, track->mover,
                 With(session, id, [on = !track->mover](Session& now) { now.SetMover(on); }));
  if (!track->bus && !track->mover) {
    menu.addSeparator();
    const auto bounce = [&](const juce::String& name, bool in_place) {
      menu.addItem(name, session.CanBounce(id), false, With(session, id, [=](Session& now) {
                     now.on_bounce({.track = id, .in_place = in_place});
                   }));
    };
    bounce("Bounce in Place", true);
    bounce("Bounce to New Track", false);
  }
  menu.addSeparator();
  AddTracks(menu, session);
  menu.addSeparator();
  menu.addItem("Delete Track", With(session, id, [](Session& now) { now.DeleteTrack(); }));
  return menu;
}

}  // namespace studio
