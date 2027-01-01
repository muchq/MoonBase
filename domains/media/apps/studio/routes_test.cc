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
  void Choose(const juce::String& text) {
    if (const auto* const item = Find(RoutesMenu(session), text)) item->action();
  }
  void Choose(const juce::String& bus, const juce::String& level) {
    const auto* const item = Find(RoutesMenu(session), bus);
    if (item == nullptr || item->subMenu == nullptr) FAIL() << "nothing under " << bus;
    const juce::PopupMenu levels = *item->subMenu;
    if (const auto* const at = Find(levels, level)) at->action();
  }
  const project::Track& Track(int id) const { return *project::Find(session.song(), id); }

  const juce::ScopedJuceInitialiser_GUI juce_;
  Session session{juce::File("/nonexistent"),
                  juce::File(::testing::TempDir()).getChildFile("Untitled.mqstudio")};
};

TEST_F(RoutesTest, ATrackGoesToTheMixOrABus) {
  EXPECT_EQ(RoutesOf(session), "To the mix");
  EXPECT_EQ(Lines(RoutesMenu(session)),
            (std::vector<juce::String>{"[Kick goes to]", "The mix *", "Drums", "Echo", "New bus",
                                       "[It also sends to]", "Drums", "Echo", "New bus for it"}));
  Choose("Drums");
  EXPECT_EQ(Track(1).out, 3);
  EXPECT_EQ(session.undoes(), "sending Kick to Drums");
  EXPECT_EQ(RoutesOf(session), "To Drums");
  // All of it goes there, so there is no more to send.
  EXPECT_EQ(Lines(RoutesMenu(session)),
            (std::vector<juce::String>{"[Kick goes to]", "The mix", "Drums *", "Echo", "New bus",
                                       "[It also sends to]", "Echo", "New bus for it"}));
  Choose("The mix");
  EXPECT_EQ(Track(1).out, 0);
  EXPECT_EQ(session.undoes(), "sending Kick to the mix");
}

TEST_F(RoutesTest, SendsAreAsLoudAsIsChosen) {
  EXPECT_TRUE(Track(1).sends.empty());
  session.SetSend(4, -6.0);
  EXPECT_EQ(Track(1).sends, (std::vector<project::Send>{{4, -6.0}}));
  EXPECT_EQ(session.undoes(), "changing a send");
  EXPECT_EQ(RoutesOf(session), "To the mix, 1 send");
  Choose("Echo, -6 dB", "-12 dB");
  EXPECT_EQ(Track(1).sends, (std::vector<project::Send>{{4, -12.0}}));
  session.SetSend(3, 0.0);
  EXPECT_EQ(RoutesOf(session), "To the mix, 2 sends");
  Choose("Drums, 0 dB", "Off");
  EXPECT_EQ(Track(1).sends, (std::vector<project::Send>{{4, -12.0}}));
  Choose("Echo");  // Going there takes the place of the send.
  EXPECT_EQ(Track(1).out, 4);
  EXPECT_TRUE(Track(1).sends.empty());
  session.SetSend(4, 0.0);  // As it is there already.
  EXPECT_TRUE(Track(1).sends.empty());
}

TEST_F(RoutesTest, ASendWithACurveIsAsLoudAsThatSays) {
  session.SetSend(4, -6.0);
  session.Edit("a curve", [](auto& song) { song.tracks[0].sends[0].curve = {{0, -12.0f}}; });
  const auto* const item = Find(RoutesMenu(session), "Echo, as its lane has it");
  ASSERT_NE(item, nullptr);
  const juce::PopupMenu levels = *item->subMenu;
  for (juce::PopupMenu::MenuItemIterator each(levels); each.next();) {
    const auto& level = each.getItem();
    if (!level.isSeparator) EXPECT_EQ(level.isEnabled, level.text == "Off") << level.text;
  }
}

TEST_F(RoutesTest, NothingIsOfferedThatWouldHearItself) {
  session.Select(3);
  EXPECT_EQ(session.BusesFor(3), std::vector{4});
  EXPECT_EQ(session.BusesFor(1), (std::vector{3, 4}));
  session.SetOut(4);
  EXPECT_TRUE(session.BusesFor(4).empty());
  EXPECT_EQ(session.HeardFrom(3), (std::vector{1, 2}));
  EXPECT_EQ(session.HeardFrom(1), (std::vector{2, 3, 4}));
  EXPECT_EQ(session.HeardFrom(engine::kMix), (std::vector{1, 2, 3, 4}));
  session.Select(4);
  const auto before = session.song();
  session.SetOut(3);
  session.SetSend(3, 0.0);
  EXPECT_EQ(session.song(), before);
}

TEST_F(RoutesTest, ANewBusHasTheTrackOrSomeOfIt) {
  Choose("New bus");
  const int bus = session.track();
  EXPECT_EQ(Track(bus).name, "Bus 1");
  EXPECT_TRUE(Track(bus).bus);
  EXPECT_EQ(Track(1).out, bus);
  EXPECT_EQ(session.undoes(), "adding a bus");
  session.Select(1);
  Choose("New bus for it");
  EXPECT_EQ(Track(1).out, bus);
  EXPECT_EQ(Track(1).sends, (std::vector<project::Send>{{session.track(), Session::kFirstSend}}));
  session.AddBus();
  EXPECT_EQ(Track(1).sends.size(), 1u);
  session.Undo();
  session.Undo();
  EXPECT_TRUE(Track(1).sends.empty());
}

TEST_F(RoutesTest, DeletingABusLeavesItsTracksInTheMix) {
  session.SetOut(3);
  session.SetSend(4, 0.0);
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
  session.SetSend(4, 0.0);
  Choose("Move others instead of being heard");
  EXPECT_TRUE(Track(1).mover && Track(1).sends.empty());
  EXPECT_EQ(session.undoes(), "having Kick move others");
  EXPECT_EQ(RoutesOf(session), "Moves nothing yet");
  EXPECT_EQ(Lines(RoutesMenu(session)),
            (std::vector<juce::String>{
                "[Kick moves]", "Nothing yet. Choose it under \"Moved by\" in a lane",
                "[It has the notes and keys of]", "Bass", "Be heard instead of moving others"}));
  SetMovedBy(session, 2, {Target::Kind::kVolume}, 1, 0, -0.5f);
  EXPECT_EQ(RoutesOf(session), "Moves 1 thing");
  SetMovedBy(session, 3, {Target::Kind::kPan}, 1, 0, 0.5f);
  EXPECT_EQ(RoutesOf(session), "Moves 2 things");
  Choose("1 to Bass Volume, -33.0 dB", "Off");
  Choose("1 to Drums Pan, 100% right", "50% left");
  Choose("Bass");
  EXPECT_EQ(Track(1).follows, std::vector{2});
  EXPECT_EQ(session.undoes(), "changing whose notes Kick has");
  EXPECT_EQ(Lines(RoutesMenu(session)),
            (std::vector<juce::String>{"[Kick moves]", "1 to Drums Pan, 50% left",
                                       "[It has the notes and keys of]", "Bass *",
                                       "Be heard instead of moving others"}));
  Choose("Bass");
  EXPECT_TRUE(Track(1).follows.empty());
  Choose("Be heard instead of moving others");
  EXPECT_EQ(session.undoes(), "having Kick heard");
  EXPECT_FALSE(Track(1).mover);
  EXPECT_TRUE(Track(3).curves.signals.empty());
}

// As a plug-in has to play what moves them.
TEST_F(RoutesTest, ABusMovesNothing) {
  session.Select(3);
  for (const auto& line : Lines(RoutesMenu(session)))
    EXPECT_NE(line, "Move others instead of being heard");
  session.SetMover(true);
  EXPECT_FALSE(Track(3).mover);
}

TEST_F(RoutesTest, AMoverGoesNowhere) {
  session.SetMover(true);
  const auto before = session.song();
  session.SetOut(3);
  session.SetSend(3, 0.0);
  EXPECT_EQ(session.song(), before);
  EXPECT_TRUE(session.BusesFor(1).empty());
  session.AddBus(Session::Feed::kOut);
  EXPECT_EQ(session.song().tracks.size(), 5u);  // The bus comes all the same.
  EXPECT_EQ(Track(1).out, 0);
}

TEST_F(RoutesTest, ThereIsNothingToChooseWithoutATrack) {
  session.Edit("clearing", [](auto& song) { song.tracks.clear(); });
  EXPECT_EQ(RoutesOf(session), "");
  EXPECT_EQ(RoutesMenu(session).getNumItems(), 0);
  session.SetOut(3);
  session.SetSend(3, 0.0);
  session.AddBus(Session::Feed::kOut);
  ASSERT_EQ(session.song().tracks.size(), 1u);
  EXPECT_EQ(session.song().tracks[0].out, 0);
}

}  // namespace
}  // namespace studio
