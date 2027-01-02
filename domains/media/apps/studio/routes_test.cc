#include "domains/media/apps/studio/routes.h"

#include <gtest/gtest.h>

#include <vector>

#include "domains/media/apps/studio/target.h"

namespace studio {
namespace {

class RoutesTest : public ::testing::Test {
 protected:
  RoutesTest() {
    session.Edit("a song", [](auto& song) {
      song.tracks = {{.name = "Kick", .instrument = {}, .id = 1},
                     {.name = "Bass", .instrument = {}, .id = 2},
                     {.name = "Drums", .instrument = {}, .id = 3, .bus = true},
                     {.name = "Echo", .instrument = {}, .id = 4, .bus = true}};
    });
    session.Select(1);
  }

  // Headers are in brackets, and what is ticked has a star.
  static std::vector<juce::String> Lines(const juce::PopupMenu& menu) {
    std::vector<juce::String> lines;
    for (juce::PopupMenu::MenuItemIterator each(menu); each.next();) {
      const auto& item = each.getItem();
      if (item.isSeparator) continue;
      auto line = item.text + (item.isTicked ? " *" : "");
      if (item.isSectionHeader) line = "[" + line + "]";
      lines.push_back(line);
    }
    return lines;
  }
  static const juce::PopupMenu::Item* Find(const juce::PopupMenu& menu, const juce::String& text) {
    static juce::PopupMenu::Item found;
    for (juce::PopupMenu::MenuItemIterator each(menu); each.next();)
      if (each.getItem().text == text) return found = each.getItem(), &found;
    ADD_FAILURE() << "no " << text;
    return nullptr;
  }
  static void Choose(const juce::PopupMenu& menu, const juce::String& text) {
    if (const auto* const item = Find(menu, text)) item->action();
  }
  void Choose(const juce::String& thing, const juce::String& depth) {
    const auto* const item = Find(TargetsMenu(session, 1), thing);
    if (item == nullptr || item->subMenu == nullptr) FAIL() << "nothing under " << thing;
    const juce::PopupMenu depths = *item->subMenu;
    Choose(depths, depth);
  }
  juce::PopupMenu Menu(int track) {
    return TrackMenu(session, track, [this] { ++renames; });
  }
  const project::Track& Track(int id) const { return *project::Find(session.song(), id); }

  int renames = 0;
  const juce::ScopedJuceInitialiser_GUI juce_;
  Session session{juce::File("/nonexistent"),
                  juce::File(::testing::TempDir()).getChildFile("Untitled.mqstudio")};
};

TEST_F(RoutesTest, AddsEachKindOfTrack) {
  Choose(Menu(engine::kMix), "Add MIDI Track");
  Choose(Menu(engine::kMix), "Add Bus");
  Choose(Menu(engine::kMix), "Add Audio Track");
  ASSERT_EQ(session.song().tracks.size(), 7u);
  EXPECT_TRUE(session.song().tracks[6].audio);
  EXPECT_FALSE(session.song().tracks[4].bus);
  EXPECT_TRUE(session.song().tracks[5].bus);
}

TEST_F(RoutesTest, ATrackGoesToTheMixOrABus) {
  EXPECT_EQ(OutputOf(session, 1), "Main");
  EXPECT_EQ(Lines(OutputMenu(session, 1)),
            (std::vector<juce::String>{"Main *", "Drums", "Echo", "New Bus"}));
  session.Select(2);  // Whatever is chosen.
  Choose(OutputMenu(session, 1), "Drums");
  EXPECT_EQ(Track(1).out, 3);
  EXPECT_EQ(Track(2).out, 0);
  EXPECT_EQ(session.track(), 2);
  EXPECT_EQ(session.undoes(), "Route Kick to Drums");
  EXPECT_EQ(OutputOf(session, 1), "Drums");
  EXPECT_EQ(Lines(OutputMenu(session, 1)),
            (std::vector<juce::String>{"Main", "Drums *", "Echo", "New Bus"}));
  Choose(OutputMenu(session, 1), "Main");
  EXPECT_EQ(Track(1).out, 0);
  EXPECT_EQ(session.undoes(), "Route Kick to Main");
}

TEST_F(RoutesTest, WhatATrackSendsIsAsLoudAsIsSaid) {
  session.Select(2);
  session.SetSend(1, 4, -6.0);
  EXPECT_EQ(Track(1).sends, (std::vector<project::Send>{{4, -6.0}}));
  EXPECT_TRUE(Track(2).sends.empty());
  EXPECT_EQ(session.undoes(), "Change Send");
  session.SetSend(1, 4, -12.0);
  session.SetSend(1, 3, 0.0);
  EXPECT_EQ(Track(1).sends, (std::vector<project::Send>{{4, -12.0}, {3, 0.0}}));
  session.SetSend(1, 3, {});
  EXPECT_EQ(Track(1).sends, (std::vector<project::Send>{{4, -12.0}}));
  session.SetOut(1, 4);  // Going there takes the place of the send.
  EXPECT_TRUE(Track(1).sends.empty());
  session.SetSend(1, 4, 0.0);  // As it is there already.
  EXPECT_TRUE(Track(1).sends.empty());
}

TEST_F(RoutesTest, BouncesTheTrackThatItIsAbout) {
  std::vector<Bounce> bounces;
  session.on_bounce = [&](const Bounce& what) { bounces.push_back(what); };
  EXPECT_FALSE(Find(Menu(2), "Bounce in Place")->isEnabled);  // Without clips.
  session.Edit("a clip", [](auto& song) {
    song.tracks[1].clips = {{.id = 90, .name = "", .length = 960}};
    song.tracks[1].places = {{.clip = 90, .start = 0, .length = 960}};
  });
  Choose(Menu(2), "Bounce in Place");
  Choose(Menu(2), "Bounce to New Track");
  ASSERT_EQ(bounces.size(), 2u);
  EXPECT_EQ(bounces[0].track, 2);
  EXPECT_TRUE(bounces[0].in_place);
  EXPECT_FALSE(bounces[1].in_place);
}

TEST_F(RoutesTest, ATrackHasAMenu) {
  session.Edit("an instrument", [](auto& song) { song.tracks[0].instrument = project::Plugin(); });
  const std::vector<juce::String> adds{"Add MIDI Track", "Add Audio Track", "Add Bus"};
  EXPECT_EQ(Lines(Menu(1)), (std::vector<juce::String>{
                                "Rename...", "Output", "Group into New Bus", "Send to New Bus",
                                "Use as Modulator", "Bounce in Place", "Bounce to New Track",
                                "Add MIDI Track", "Add Audio Track", "Add Bus", "Delete Track"}));
  EXPECT_EQ(
      Lines(Menu(3)),  // A bus has no notes to move anything with.
      (std::vector<juce::String>{"Rename...", "Output", "Group into New Bus", "Send to New Bus",
                                 "Add MIDI Track", "Add Audio Track", "Add Bus", "Delete Track"}));
  EXPECT_EQ(Lines(Menu(engine::kMix)), adds);
  EXPECT_EQ(Lines(Menu(99)), adds);
  Choose(Menu(1), "Rename...");
  EXPECT_EQ(renames, 1);
  session.Select(2);
  Choose(Menu(1), "Use as Modulator");
  EXPECT_TRUE(Track(1).mover);
  EXPECT_EQ(Lines(Menu(1)),
            (std::vector<juce::String>{"Rename...", "Use as Modulator *", "Add MIDI Track",
                                       "Add Audio Track", "Add Bus", "Delete Track"}));
  Choose(Menu(1), "Use as Modulator");
  EXPECT_FALSE(Track(1).mover);
}

// Another plug-in's settings can be awaited meanwhile.
TEST_F(RoutesTest, AMenuOfATrackThatHasGoneDoesNothing) {
  session.Edit("an instrument", [](auto& song) { song.tracks[0].instrument = project::Plugin(); });
  const auto menu = Menu(1), output = OutputMenu(session, 1);
  session.SetMover(true);
  const auto targets = TargetsMenu(session, 1);
  session.Select(1);
  session.DeleteTrack();
  const auto before = session.song();
  for (const char* const each :
       {"Group into New Bus", "Send to New Bus", "Use as Modulator", "Delete Track"})
    Choose(menu, each);
  for (const char* const each : {"Main", "Drums", "New Bus"}) Choose(output, each);
  for (const char* const each : {"Bass", "Use as Instrument"}) Choose(targets, each);
  EXPECT_EQ(session.song(), before);
}

TEST_F(RoutesTest, NothingIsOfferedThatWouldHearItself) {
  EXPECT_EQ(session.BusesFor(3), std::vector{4});
  EXPECT_EQ(session.BusesFor(1), (std::vector{3, 4}));
  session.SetOut(3, 4);
  EXPECT_TRUE(session.BusesFor(4).empty());
  EXPECT_EQ(session.HeardFrom(3), (std::vector{1, 2}));
  EXPECT_EQ(session.HeardFrom(1), (std::vector{2, 3, 4}));
  EXPECT_EQ(session.HeardFrom(engine::kMix), (std::vector{1, 2, 3, 4}));
  const auto before = session.song();
  session.SetOut(4, 3);
  session.SetSend(4, 3, 0.0);
  EXPECT_EQ(session.song(), before);
}

TEST_F(RoutesTest, ANewBusHasTheTrackOrSomeOfIt) {
  Choose(OutputMenu(session, 1), "New Bus");
  const int bus = session.track();
  EXPECT_EQ(Track(bus).name, "Bus 1");
  EXPECT_TRUE(Track(bus).bus);
  EXPECT_EQ(Track(1).out, bus);
  EXPECT_EQ(session.undoes(), "Add Bus");
  Choose(Menu(1), "Send to New Bus");
  EXPECT_EQ(Track(1).out, bus);
  EXPECT_EQ(Track(1).sends, (std::vector<project::Send>{{session.track(), Session::kFirstSend}}));
  session.AddBus();
  EXPECT_EQ(Track(1).sends.size(), 1u);
  session.Undo();
  session.Undo();
  EXPECT_TRUE(Track(1).sends.empty());
}

TEST_F(RoutesTest, DeletingABusLeavesItsTracksInTheMix) {
  session.SetOut(1, 3);
  session.SetSend(1, 4, 0.0);
  session.Select(3);
  session.DeleteTrack();
  EXPECT_EQ(Track(1).out, 0);
  EXPECT_EQ(Track(1).sends.size(), 1u);
  session.Undo();
  EXPECT_EQ(Track(1).out, 3);
}

TEST_F(RoutesTest, ATrackCanMoveOthersInsteadOfBeingHeard) {
  session.Edit("instruments", [](auto& song) {
    for (int i : {0, 1}) song.tracks[static_cast<size_t>(i)].instrument = project::Plugin();
  });
  session.SetSend(1, 4, 0.0);
  EXPECT_EQ(TargetsOf(session, 1), "");
  EXPECT_EQ(TargetsMenu(session, 1).getNumItems(), 0);
  session.SetMover(true);
  EXPECT_TRUE(Track(1).mover && Track(1).sends.empty());
  EXPECT_EQ(session.undoes(), "Use Kick as Modulator");
  EXPECT_EQ(TargetsOf(session, 1), "No targets");
  session.AddAudioTrack();  // Which has no notes.
  EXPECT_EQ(Lines(TargetsMenu(session, 1)),
            (std::vector<juce::String>{"[Targets]", "No targets. Assign from an automation lane.",
                                       "[MIDI From]", "Bass", "Use as Instrument"}));
  SetMovedBy(session, 2, {Target::Kind::kVolume}, 1, 0, -0.5f);
  EXPECT_EQ(TargetsOf(session, 1), "1 target");
  SetMovedBy(session, 3, {Target::Kind::kPan}, 1, 0, 0.5f);
  EXPECT_EQ(TargetsOf(session, 1), "2 targets");
  Choose("1 to Bass Volume, -33.0 dB", "Off");
  Choose("1 to Drums Pan, 100R", "50L");
  Choose(TargetsMenu(session, 1), "Bass");
  EXPECT_EQ(Track(1).follows, std::vector{2});
  EXPECT_EQ(session.undoes(), "Change Kick MIDI Input");
  EXPECT_EQ(Lines(TargetsMenu(session, 1)),
            (std::vector<juce::String>{"[Targets]", "1 to Drums Pan, 50L", "[MIDI From]", "Bass *",
                                       "Use as Instrument"}));
  Choose(TargetsMenu(session, 1), "Bass");
  EXPECT_TRUE(Track(1).follows.empty());
  Choose(TargetsMenu(session, 1), "Use as Instrument");
  EXPECT_EQ(session.undoes(), "Use Kick as Instrument");
  EXPECT_FALSE(Track(1).mover);
  EXPECT_TRUE(Track(3).curves.signals.empty());
}

// As a plug-in has to play what moves them.
TEST_F(RoutesTest, ABusOrAudioMovesNothing) {
  session.Select(3);
  session.SetMover(true);
  EXPECT_FALSE(Track(3).mover);
  session.AddAudioTrack();
  session.SetMover(true);
  EXPECT_FALSE(Track(session.track()).mover);
}

TEST_F(RoutesTest, AMoverGoesNowhere) {
  session.SetMover(true);
  EXPECT_EQ(OutputMenu(session, 1).getNumItems(), 0);
  const auto before = session.song();
  session.SetOut(1, 3);
  session.SetSend(1, 3, 0.0);
  EXPECT_EQ(session.song(), before);
  EXPECT_TRUE(session.BusesFor(1).empty());
  session.AddBus(Session::Feed::kOut);
  EXPECT_EQ(session.song().tracks.size(), 5u);  // The bus comes all the same.
  EXPECT_EQ(Track(1).out, 0);
}

TEST_F(RoutesTest, ThereIsNothingToChooseWithoutATrack) {
  session.Edit("clearing", [](auto& song) { song.tracks.clear(); });
  EXPECT_EQ(TargetsOf(session, 1), "");
  EXPECT_EQ(OutputMenu(session, 1).getNumItems(), 0);
  session.SetOut(1, 3);
  session.SetSend(1, 3, 0.0);
  session.AddBus(Session::Feed::kOut);
  ASSERT_EQ(session.song().tracks.size(), 1u);
  EXPECT_EQ(session.song().tracks[0].out, 0);
}

}  // namespace
}  // namespace studio
