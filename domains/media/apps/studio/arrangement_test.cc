#include "domains/media/apps/studio/arrangement.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <thread>
#include <utility>
#include <vector>

#include "domains/media/apps/studio/lane.h"
#include "domains/media/libs/audio/testing/repaints.h"
#include "domains/media/libs/engine/testing/wav.h"

namespace studio {
namespace {

using engine::Loop;
using engine::Note;
using project::Place;

constexpr engine::Tick kBeat = engine::kTicksPerBeat, kBar = 4 * kBeat;

class ArrangementTest : public ::testing::Test {
 protected:
  ArrangementTest() {
    view.setLookAndFeel(&look);
    session.on_change = [this] { view.Refresh(); };
    view.setSize(Arrangement::kHeads + 640, Arrangement::kRuler + 5 * Arrangement::kRow);
    session.Edit("two tracks", [](auto& song) {
      song.tracks.push_back({.name = "Track 2", .instrument = {}, .id = 2});
      for (auto& track : song.tracks) {
        track.clips = {
            {.id = 9, .name = "Riff", .length = kBar, .notes = std::vector<Note>{{0, 9}}}};
        track.places = {{.clip = 9, .start = kBar, .length = kBar}};
      }
    });
    session.Select(1);
  }
  ~ArrangementTest() override {
    session.on_change = [] {};
  }

  juce::MouseEvent Event(juce::Point<int> at, juce::Point<int> from, int modifiers = 0) {
    const auto now = juce::Time::getCurrentTime();
    return {juce::Desktop::getInstance().getMainMouseSource(),
            at.toFloat(),
            juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier | modifiers),
            0.0f,
            0.0f,
            0.0f,
            0.0f,
            0.0f,
            &view,
            &view,
            now,
            from.toFloat(),
            now,
            1,
            at != from};
  }
  void Press(juce::Point<int> at, int modifiers = 0) { view.mouseDown(Event(at, at, modifiers)); }
  void Drag(juce::Point<int> from, juce::Point<int> to, int modifiers = 0) {
    Press(from, modifiers);
    view.mouseDrag(Event(to, from, modifiers));
    view.mouseUp(Event(to, from, modifiers));
  }
  void Click(juce::Point<int> at) {
    Press(at);
    view.mouseUp(Event(at, at));
  }
  void ClickHead(int row) {
    auto& heads = *view.findChildWithID("heads");
    const auto at = heads.getLocalPoint(&view, juce::Point(10, At(static_cast<size_t>(row), 0).y));
    heads.mouseDown(Event(at, at));
  }
  void OpenLane(int track) {
    auto* const head =
        view.findChildWithID("heads")->findChildWithID("track " + juce::String(track));
    dynamic_cast<juce::Button&>(*head->findChildWithID("automation")).onClick();
  }
  Lane* LaneOf(int track) {
    return dynamic_cast<Lane*>(
        view.findChildWithID("lanes")->findChildWithID("lane " + juce::String(track)));
  }
  void DoubleClick(juce::Point<int> at) {
    Click(at);
    Click(at);
    view.mouseDoubleClick(Event(at, at));
  }
  // The middle of a track, at a tick.
  juce::Point<int> At(size_t row, double tick) const {
    return {view.XOf(tick), Arrangement::kRuler + static_cast<int>(row) * Arrangement::kRow +
                                Arrangement::kRow / 2};
  }
  juce::Point<int> Ruler(double tick) const { return {view.XOf(tick), Arrangement::kRuler / 2}; }
  const std::vector<Place>& Places(size_t row = 0) const {
    return session.song().tracks[row].places;
  }

  const juce::ScopedJuceInitialiser_GUI juce_;
  Session session{juce::File("/nonexistent/engine"),
                  juce::File(::testing::TempDir()).getChildFile("Untitled.mqstudio")};
  Transport transport{session};
  audio::look::LookAndFeel look{audio::look::kSlate};
  Arrangement view{session, transport};
};

TEST_F(ArrangementTest, EachPixelIsATick) {
  EXPECT_EQ(view.XOf(0), Arrangement::kHeads);
  EXPECT_EQ(view.XOf(kBeat), Arrangement::kHeads + 16);
  EXPECT_EQ(view.TickAt(Arrangement::kHeads + 32), 2 * kBeat);
}

TEST_F(ArrangementTest, AClickChoosesATrackAndItsClip) {
  ClickHead(1);
  EXPECT_EQ(session.track(), 2);
  EXPECT_FALSE(view.chosen());
  Click(At(0, 1.5 * kBar));
  EXPECT_EQ(session.track(), 1);
  EXPECT_EQ(view.chosen(), (Arrangement::Chosen{1, {9, kBar, kBar}}));
  Click(At(0, 3 * kBar));
  EXPECT_FALSE(view.chosen());
  EXPECT_EQ(session.undoes(), "two tracks");  // Neither is an edit.
}

TEST_F(ArrangementTest, TheMixerTakesThePlaceOfTheTracks) {
  const auto key = [&](const char* id) -> juce::Button& {
    return dynamic_cast<juce::Button&>(*view.findChildWithID(id));
  };
  auto& heads = *view.findChildWithID("heads");
  auto& mixer = *view.findChildWithID("mixer");
  view.Show(Layout::kMixer);
  EXPECT_TRUE(view.layout() == Layout::kMixer && mixer.isVisible());
  EXPECT_FALSE(heads.isVisible() || view.findChildWithID("lanes")->isVisible());
  EXPECT_EQ(mixer.getBounds(), view.getLocalBounds());
  for (const char* const id : {"show mixer", "expand mixer"}) {
    EXPECT_LE(key(id).getBottom(), Mixer::kTop);
    EXPECT_GT(view.getIndexOfChildComponent(&key(id)), view.getIndexOfChildComponent(&mixer));
  }
  EXPECT_FALSE(view.findChildWithID("canvas")->isVisible());
  view.Tick();
  EXPECT_FALSE(view.findChildWithID("line")->isVisible());
  session.AddTrack();
  const auto strip = "strip " + juce::String(session.track());
  EXPECT_NE(mixer.findChildWithID(strip), nullptr);
  view.Show(Layout::kTracks);
  EXPECT_EQ(view.layout(), Layout::kTracks);
  EXPECT_TRUE(heads.isVisible() && view.findChildWithID("lanes")->isVisible());
  session.DeleteTrack();
  view.Show(Layout::kMixer);
  EXPECT_EQ(mixer.findChildWithID(strip), nullptr);
  view.Show(Layout::kTracks);
  view.Tick();
  EXPECT_TRUE(view.findChildWithID("canvas")->isVisible());
  EXPECT_TRUE(view.findChildWithID("line")->isVisible());
}

class LayoutTest : public ArrangementTest {
 protected:
  LayoutTest() { view.setSize(Arrangement::kHeads + 640, 90 * audio::look::kGrid); }

  static juce::Component& In(Arrangement& in, const char* id) { return *in.findChildWithID(id); }
  juce::Component& In(const char* id) { return In(view, id); }
  void Press(const char* id) { dynamic_cast<juce::Button&>(In(id)).onClick(); }
  // Of the window, as the mixer's is the rest.
  int Tracks() { return In("canvas").getHeight(); }
  void DragDivider(int by) {
    auto& divider = In("divider");
    // It is where the mouse is by the time of the next one.
    const auto at = divider.getBounds().getCentre();
    const auto event = [&](int y) {
      return Event(at.translated(0, y), at).getEventRelativeTo(&divider);
    };
    divider.mouseDown(event(0));
    divider.mouseDrag(event(by / 2));
    divider.mouseDrag(event(by));
    divider.mouseUp(event(by));
  }
};

TEST_F(LayoutTest, OneKeyOpensAndClosesTheMixerAndAnotherExpandsIt) {
  const auto lit = [&](const char* id) {
    return dynamic_cast<juce::Button&>(In(id)).getToggleState();
  };
  EXPECT_FALSE(lit("show mixer") || In("expand mixer").isVisible());
  Press("show mixer");
  EXPECT_EQ(view.layout(), Layout::kBoth);
  EXPECT_TRUE(lit("show mixer") && In("expand mixer").isVisible() && !lit("expand mixer"));
  Press("expand mixer");
  EXPECT_EQ(view.layout(), Layout::kMixer);
  EXPECT_TRUE(lit("show mixer") && lit("expand mixer"));
  Press("show mixer");
  EXPECT_EQ(view.layout(), Layout::kTracks);
  EXPECT_FALSE(lit("show mixer") || In("expand mixer").isVisible());
  Press("show mixer");  // As it was.
  EXPECT_EQ(view.layout(), Layout::kMixer);
  Press("expand mixer");
  EXPECT_EQ(view.layout(), Layout::kBoth);
}

// Or the key would seem to do nothing but close the roll.
TEST_F(LayoutTest, TheMixerComesFromUnderTheRoll) {
  view.Show(Layout::kBoth);
  DoubleClick(At(0, 1.5 * kBar));
  ASSERT_TRUE(view.roll().spot());
  EXPECT_FALSE(view.mixing());
  view.ToggleMixer();
  EXPECT_TRUE(view.mixing());
  EXPECT_EQ(view.layout(), Layout::kBoth);
}

TEST_F(LayoutTest, TheMixerGoesUnderTheTracks) {
  Press("show mixer");
  EXPECT_EQ(view.layout(), Layout::kBoth);
  for (const char* const id : {"canvas", "heads", "lanes", "mixer", "divider"})
    EXPECT_TRUE(In(id).isVisible()) << id;
  EXPECT_EQ(In("mixer").getBounds(), view.getLocalBounds().withTop(Tracks()));
  EXPECT_LT(Tracks(), view.getHeight());
  const auto& strip = *In("mixer").findChildWithID("strip 1");
  EXPECT_EQ(strip.getY(), In("divider").getHeight());
  view.Tick();
  EXPECT_TRUE(In("line").isVisible());
  for (const char* const id : {"heads", "lanes", "line"})
    EXPECT_EQ(In(id).getBottom(), Tracks()) << id;
  for (const auto other : {Layout::kTracks, Layout::kMixer}) {
    view.Show(other);
    EXPECT_FALSE(In("divider").isVisible());
    EXPECT_EQ(Tracks(), view.getHeight());
  }
  EXPECT_EQ(strip.getY(), Mixer::kTop);
}

TEST_F(LayoutTest, TheDividerStopsWhereEitherWouldHaveNoRoom) {
  view.Show(Layout::kBoth);
  const int before = Tracks();
  DragDivider(-40);
  EXPECT_EQ(Tracks(), before - 40);
  DragDivider(-5000);
  EXPECT_EQ(Tracks(), Arrangement::kLeast);
  DragDivider(5000);
  EXPECT_EQ(view.getHeight() - Tracks(), Mixer::kLeast);
  // Nor is any more than that kept for a bigger window.
  DragDivider(-5000);
  view.setSize(view.getWidth(), view.getHeight() + 300);
  EXPECT_EQ(Tracks(), Arrangement::kLeast + 300);
}

TEST_F(LayoutTest, TheMixerHasItsHeightBackOnceThereIsRoom) {
  view.Show(Layout::kBoth);
  DragDivider(-100);
  const int mixer = view.getHeight() - Tracks();
  const int all = view.getHeight();
  view.setSize(view.getWidth(), Arrangement::kLeast + Mixer::kLeast);
  EXPECT_EQ(Tracks(), Arrangement::kLeast);
  view.setSize(view.getWidth(), all);
  EXPECT_EQ(view.getHeight() - Tracks(), mixer);
}

TEST_F(LayoutTest, IsKept) {
  int kept = 0;
  view.on_layout = [&] { ++kept; };
  view.Show(Layout::kBoth);
  EXPECT_EQ(kept, 1);
  DragDivider(-100);
  EXPECT_EQ(kept, 2);  // Once it is let go.
  Arrangement next{session, transport};
  next.setSize(view.getWidth(), view.getHeight());
  next.Restore(view.Kept());
  EXPECT_EQ(next.layout(), Layout::kBoth);
  EXPECT_EQ(In(next, "mixer").getBounds(), In("mixer").getBounds());
  view.Show(Layout::kMixer);
  next.Restore(view.Kept());
  EXPECT_EQ(next.layout(), Layout::kMixer);
  next.Show(Layout::kBoth);
  view.Show(Layout::kBoth);
  EXPECT_EQ(In(next, "mixer").getBounds(), In("mixer").getBounds());
  const int height = In(next, "mixer").getHeight();
  for (const char* const none : {"", "sideways", "both", "both -7"}) {
    next.Restore(none);
    EXPECT_EQ(next.layout(),
              juce::String(none).startsWith("both") ? Layout::kBoth : Layout::kTracks);
    next.Show(Layout::kBoth);
    EXPECT_EQ(In(next, "mixer").getHeight(), height) << none;
  }
  next.Restore("both 999999999");
  EXPECT_EQ(In(next, "canvas").getHeight(), Arrangement::kLeast);
}

// Or Delete would take a clip of a track that the player has left.
TEST_F(LayoutTest, ChoosingAStripChoosesNoClip) {
  view.Show(Layout::kBoth);
  for (const int track : {1, 2}) {
    Click(At(0, 1.5 * kBar));
    ASSERT_TRUE(view.chosen());
    auto& mixer = view.mixer();
    const auto at =
        mixer.findChildWithID("strip " + juce::String(track))->getPosition() + juce::Point(20, 10);
    mixer.mouseDown(Event(at, at));
    EXPECT_FALSE(view.chosen());
    EXPECT_EQ(session.track(), track);
  }
}

TEST_F(LayoutTest, TheChosenTrackStaysInSightOverTheMixer) {
  for (int i = 0; i < 6; ++i) session.AddTrack();
  const auto seen = [&] {
    const auto* const head = In("heads").findChildWithID("track " + juce::String(session.track()));
    return In("heads").getLocalBounds().contains(head->getBounds());
  };
  EXPECT_TRUE(seen());
  view.Show(Layout::kBoth);
  EXPECT_TRUE(seen());
  session.Select(1);
  EXPECT_TRUE(seen());
  session.Select(session.song().tracks.back().id);
  EXPECT_TRUE(seen());
}

TEST_F(LayoutTest, TheRollIsOverBoth) {
  view.Show(Layout::kBoth);
  DoubleClick(At(0, 1.5 * kBar));
  ASSERT_TRUE(view.roll().spot());
  EXPECT_EQ(view.roll().getBounds(), view.getLocalBounds());
  // But not once another is asked for, or that would seem to do nothing.
  for (const auto next : {Layout::kTracks, Layout::kBoth, Layout::kMixer}) {
    view.Show(Layout::kBoth);
    DoubleClick(At(0, 1.5 * kBar));
    ASSERT_TRUE(view.roll().spot());
    view.Show(next);
    EXPECT_FALSE(view.roll().spot());
  }
}

TEST_F(LayoutTest, ADeviceOnAStripChoosesNoClipEither) {
  view.Show(Layout::kBoth);
  Click(At(0, 1.5 * kBar));
  ASSERT_TRUE(view.chosen());
  view.mixer().show = [](const juce::PopupMenu&, juce::Component*) {};
  auto* const add =
      view.mixer().findChildWithID("strip 2")->findChildWithID("effects")->findChildWithID("add");
  dynamic_cast<Device&>(*add).clicked(juce::ModifierKeys::leftButtonModifier);
  EXPECT_FALSE(view.chosen());
  EXPECT_EQ(session.track(), 2);
}

TEST_F(LayoutTest, ATrackIsNamedOverTheMixer) {
  view.Show(Layout::kBoth);
  for (const bool mover : {false, true}) {
    session.Edit("a modulator", [&](auto& song) { song.tracks[0].mover = mover; });
    view.RenameTrack();
    EXPECT_EQ(view.layout(), Layout::kBoth);
    auto& name = *In("heads").findChildWithID("track 1")->findChildWithID("name");
    EXPECT_TRUE(dynamic_cast<juce::Label&>(name).isBeingEdited());
    dynamic_cast<juce::Label&>(name).hideEditor(true);
  }
}

TEST_F(LayoutTest, TheMixerUnderTheTracksFollowsTheSong) {
  view.Show(Layout::kBoth);
  session.AddTrack();
  EXPECT_NE(view.mixer().findChildWithID("strip " + juce::String(session.track())), nullptr);
}

TEST_F(LayoutTest, EachPartHasTheMouseWhereItShows) {
  view.setVisible(true);
  view.Show(Layout::kBoth);
  const auto at = [&](const char* id) {
    return view.getComponentAt(In(id).getBounds().getCentre());
  };
  EXPECT_EQ(at("divider"), &In("divider"));
  for (const char* const key : {"show mixer", "expand mixer"}) EXPECT_EQ(at(key), &In(key));
  DoubleClick(At(0, 1.5 * kBar));
  for (const char* const under : {"divider", "show mixer", "mixer"}) {
    const auto* const there = at(under);
    EXPECT_TRUE(there == &view.roll() || view.roll().isParentOf(there)) << under;
  }
}

// As its key can be pressed by then.
TEST_F(LayoutTest, ADragOfTheDividerEndsWithTheLayout) {
  view.Show(Layout::kBoth);
  const auto before = In("mixer").getBounds();
  for (const auto other : {Layout::kTracks, Layout::kMixer}) {
    view.Show(other);
    DragDivider(-50);
    view.Show(Layout::kBoth);
    EXPECT_EQ(In("mixer").getBounds(), before);
  }
}

TEST_F(LayoutTest, TheTracksAreWhereTheyWereAfterTheMixer) {
  for (int i = 0; i < 20; ++i) session.AddTrack();
  session.Select(1);
  juce::MouseWheelDetails wheel{};
  wheel.deltaY = -2.0f;
  view.mouseWheelMove(Event({400, 200}, {400, 200}), wheel);
  const auto top = [&] { return In("heads").findChildWithID("track 1")->getY(); };
  const int before = top();
  ASSERT_LT(before, -Arrangement::kRow);
  for (const auto layout : {Layout::kTracks, Layout::kMixer, Layout::kTracks}) view.Show(layout);
  EXPECT_EQ(top(), before);
}

TEST_F(LayoutTest, APinchOverTheMixerLeavesTheTracks) {
  view.Show(Layout::kBoth);
  const int beat = view.XOf(kBeat);
  auto& mixer = view.mixer();
  mixer.mouseMagnify(Event({400, 50}, {400, 50}), 2.0f);
  EXPECT_EQ(view.XOf(kBeat), beat);
}

TEST_F(LayoutTest, AddingATrackInTheMixerChoosesNoClip) {
  view.Show(Layout::kBoth);
  Click(At(0, 1.5 * kBar));
  ASSERT_TRUE(view.chosen());
  const juce::Point after{2 * Mixer::kStrip + 20, Mixer::kDivider + audio::look::kGrid};
  view.mixer().mouseDown(Event(after, after));
  EXPECT_EQ(session.song().tracks.size(), 3u);
  EXPECT_FALSE(view.chosen());
}

// Or Delete would take a clip that nobody can see.
TEST_F(ArrangementTest, NoClipIsChosenInTheMixer) {
  DoubleClick(At(0, 1.5 * kBar));
  ASSERT_TRUE(view.roll().spot());
  view.Show(Layout::kMixer);
  EXPECT_FALSE(view.roll().spot() || view.chosen());
  view.Show(Layout::kTracks);
  OpenLane(1);
  Click(At(0, 1.5 * kBar));
  ASSERT_TRUE(view.chosen());
  view.Show(Layout::kMixer);
  EXPECT_FALSE(view.chosen() || view.point());
}

TEST_F(ArrangementTest, ATrackIsNamedOnItsStripWhileThatIsShown) {
  const auto typing = [&](const char* of, const char* id) {
    auto& name = *view.findChildWithID(of)->findChildWithID(id)->findChildWithID("name");
    return dynamic_cast<juce::Label&>(name).isBeingEdited();
  };
  view.Show(Layout::kMixer);
  view.RenameTrack();
  EXPECT_TRUE(typing("mixer", "strip 1"));
  EXPECT_FALSE(typing("heads", "track 1"));
  // Which has none.
  session.Edit("a modulator", [](auto& song) { song.tracks[0].mover = true; });
  view.RenameTrack();
  EXPECT_EQ(view.layout(), Layout::kTracks);
  EXPECT_TRUE(typing("heads", "track 1"));
}

TEST_F(ArrangementTest, EachHeadIsBesideItsClips) {
  auto& heads = *view.findChildWithID("heads");
  for (const int row : {0, 1}) {
    const auto* const head = heads.findChildWithID("track " + juce::String(row + 1));
    EXPECT_EQ(view.getLocalPoint(head, juce::Point<int>()),
              juce::Point(0, Arrangement::kRuler + row * Arrangement::kRow));
  }
}

// Or Delete would take a clip of a track that the player has left.
TEST_F(ArrangementTest, ChoosingATrackByItsHeadOrAddingOneChoosesNoClip) {
  for (const int row : {0, 1, 2, 3}) {
    Click(At(0, 1.5 * kBar));
    EXPECT_TRUE(view.chosen());
    ClickHead(row);
    EXPECT_FALSE(view.chosen()) << row;
  }
}

TEST_F(ArrangementTest, UnderTheTracksIsAnother) {
  ClickHead(3);  // After the mix.
  EXPECT_EQ(session.song().tracks.size(), 3u);
  EXPECT_EQ(session.track(), session.song().tracks[2].id);
  Click(At(4, kBar));  // But not where the clips would be.
  ClickHead(5);
  EXPECT_EQ(session.song().tracks.size(), 3u);
}

TEST_F(ArrangementTest, AClipMovesByBeats) {
  Drag(At(0, 1.5 * kBar), At(0, 1.5 * kBar + 2.3 * kBeat));
  EXPECT_EQ(Places(), (std::vector<Place>{{9, kBar + 2 * kBeat, kBar}}));
  EXPECT_EQ(Places(1), (std::vector<Place>{{9, kBar, kBar}}));
  EXPECT_EQ(session.undoes(), "Move Clip");
  EXPECT_EQ(view.chosen()->place, Places()[0]);
  Drag(At(0, 2 * kBar), At(0, -10 * kBar));
  EXPECT_EQ(Places()[0].start, 0);
  session.Undo();
  EXPECT_EQ(Places()[0].start, kBar + 2 * kBeat);
}

TEST_F(ArrangementTest, OrAnywhereWithAlt) {
  Drag(At(0, 1.5 * kBar), At(0, 1.5 * kBar + 2.25 * kBeat), juce::ModifierKeys::altModifier);
  EXPECT_EQ(Places()[0].start, kBar + 9 * kBeat / 4);
}

// As drawing all of it is slow, in a big window more so.
TEST_F(ArrangementTest, IsOnlyDrawnAgainForAnotherBeat) {
  audio::testing::Repaints repaints(*view.findChildWithID("canvas"));
  const auto edge = At(0, 2 * kBar).translated(-3, 0);
  for (const auto from : {At(0, 1.5 * kBar), edge, Ruler(4 * kBar), At(0, 4 * kBar)}) {
    Press(from);
    const auto drag = [&](int x) {
      const int before = repaints.count();
      view.mouseDrag(Event(from.translated(x, 0), from));
      return repaints.count() - before;
    };
    drag(32);  // Two beats, of 16 pixels.
    for (const int x : {33, 35, 31, 32}) EXPECT_EQ(drag(x), 0) << from.x << " " << x;
    EXPECT_EQ(drag(48), 1) << from.x;
    view.mouseUp(Event(from.translated(48, 0), from));
    if (!view.selection()) session.Undo();
  }
}

TEST_F(ArrangementTest, SelectingLetsGoOfTheClipAtOnce) {
  const auto from = At(0, 1.5 * kBar);
  Press(from, juce::ModifierKeys::shiftModifier);
  ASSERT_TRUE(view.chosen());
  audio::testing::Repaints repaints(*view.findChildWithID("canvas"));
  view.mouseDrag(Event(from.translated(5, 0), from, juce::ModifierKeys::shiftModifier));
  EXPECT_FALSE(view.chosen());
  EXPECT_FALSE(view.selection());  // Not a beat yet.
  EXPECT_EQ(repaints.count(), 1);
}

TEST_F(ArrangementTest, StretchingAClipRepeatsIt) {
  const auto edge = At(0, 2 * kBar).translated(-3, 0);
  Drag(edge, At(0, 5 * kBar));
  EXPECT_EQ(Places(), (std::vector<Place>{{9, kBar, 4 * kBar}}));
  EXPECT_EQ(session.undoes(), "Resize Clip");
  EXPECT_EQ(project::NotesOf(session.song().tracks[0]).size(), 4u);
  Drag(At(0, 5 * kBar).translated(-3, 0), At(0, 0));
  EXPECT_EQ(Places()[0].length, kBeat);  // The least.
}

TEST_F(ArrangementTest, CuttingAClipAtItsStartLeavesTheRestWhereItIs) {
  Drag(At(0, kBar).translated(2, 0), At(0, kBar + 2 * kBeat).translated(2, 0));
  EXPECT_EQ(
      Places()[0],
      (Place{.clip = 9, .start = kBar + 2 * kBeat, .length = 2 * kBeat, .offset = 2 * kBeat}));
  EXPECT_EQ(session.undoes(), "Trim Clip");
  EXPECT_EQ(view.chosen()->place, Places()[0]);
  // Never to nothing, and no earlier than the song.
  Drag(At(0, kBar + 2 * kBeat).translated(2, 0), At(0, 3 * kBar));
  EXPECT_EQ(Places()[0].start, 2 * kBar - kBeat);
  Drag(At(0, 2 * kBar - kBeat).translated(2, 0), At(0, -2 * kBar));
  EXPECT_EQ(Places()[0], (Place{.clip = 9, .start = 0, .length = 2 * kBar}));
}

TEST_F(ArrangementTest, AClipIsSplitInTwo) {
  Click(At(0, 1.5 * kBar));
  EXPECT_TRUE(view.can_split(kBar + kBeat));
  view.SplitClip(kBar + kBeat);
  const auto& track = session.song().tracks[0];
  ASSERT_EQ(track.places.size(), 2u);
  ASSERT_EQ(track.clips.size(), 2u);  // Or an edit of one would change the other.
  EXPECT_EQ(track.places[0], (Place{.clip = 9, .start = kBar, .length = kBeat}));
  EXPECT_EQ(
      track.places[1],
      (Place{
          .clip = track.clips[1].id, .start = kBar + kBeat, .length = 3 * kBeat, .offset = kBeat}));
  EXPECT_EQ(track.clips[1].notes, track.clips[0].notes);
  EXPECT_EQ(view.chosen()->place, track.places[1]);
  EXPECT_EQ(session.undoes(), "Split Clip");
  for (const engine::Tick at : {kBar, kBar + kBeat, 2 * kBar, engine::Tick{0}})
    EXPECT_FALSE(view.can_split(at)) << at;
  view.SplitClip(2 * kBar);
  EXPECT_EQ(track.places.size(), 2u);
  Click(At(0, 5 * kBar));
  EXPECT_FALSE(view.can_split(kBar + 2 * kBeat));
}

TEST_F(ArrangementTest, SplittingTheOpenClipOpensItsSecondPart) {
  DoubleClick(At(1, 1.5 * kBar));
  view.SplitClip(kBar + kBeat);
  ASSERT_EQ(Places(1).size(), 2u);
  EXPECT_EQ(view.roll().spot(), (Spot{2, Places(1)[1]}));
}

TEST_F(ArrangementTest, ItsMenuSplitsItAtTheNearestBeat) {
  const auto at = At(1, kBar + 2 * kBeat).translated(3, 0);
  session.Edit("another", [](auto& song) { song.tracks[0].places[0].start = 0; });
  const auto menu = view.MenuAt(at);
  for (juce::PopupMenu::MenuItemIterator each(menu, true); each.next();)
    if (each.getItem().text == "Split Clip Here") each.getItem().action();
  ASSERT_EQ(Places(1).size(), 2u);
  EXPECT_EQ(Places(1)[1].start, kBar + 2 * kBeat);
}

TEST_F(ArrangementTest, PressingAClipDoesNotMoveIt) {
  session.Edit("off the beat", [](auto& song) { song.tracks[0].places[0].start = 100; });
  Click(At(0, kBeat));
  EXPECT_EQ(Places()[0].start, 100);
  EXPECT_EQ(session.undoes(), "off the beat");
}

TEST_F(ArrangementTest, AShakyClickIsNotADrag) {
  session.Edit("off the beat", [](auto& song) { song.tracks[0].places[0].start = 100; });
  Drag(At(0, kBeat), At(0, kBeat).translated(2, 1));
  EXPECT_EQ(Places()[0].start, 100);
  Drag(Ruler(2.4 * kBeat), Ruler(2.4 * kBeat).translated(3, 0));
  EXPECT_FALSE(session.song().loop);
  EXPECT_EQ(transport.position(), 3 * kBeat);
}

TEST_F(ArrangementTest, AStretchIsByHowFarTheMouseGoes) {
  view.Zoom(0.5);  // 8 pixels to a beat.
  view.mouseWheelMove(Event({}, {}), {10.0f, 0.0f, false, true, false});
  const auto edge = At(0, 2 * kBar).translated(-3, 0);
  Drag(edge, edge.translated(-4, 0));  // Which is half of one, and not where the mouse is.
  EXPECT_EQ(Places()[0].length, kBar);
  Drag(edge, edge.translated(8, 0));
  EXPECT_EQ(Places()[0].length, kBar + kBeat);
}

TEST_F(ArrangementTest, AShortClipStillMovesWhenFarAway) {
  view.Zoom(0.125);  // 8 pixels to a bar.
  view.mouseWheelMove(Event({}, {}), {10.0f, 0.0f, false, true, false});
  const auto middle = At(0, 1.5 * kBar);
  Drag(middle, middle.translated(8, 0));
  EXPECT_EQ(Places(), (std::vector<Place>{{9, 2 * kBar, kBar}}));
  Drag(At(0, 3 * kBar).translated(-1, 0), At(0, 4 * kBar).translated(-1, 0));
  EXPECT_EQ(Places(), (std::vector<Place>{{9, 2 * kBar, 2 * kBar}}));
}

TEST_F(ArrangementTest, ADragFromTheCornerDoesNothing) {
  Click(At(0, 1.5 * kBar));
  Drag({10, Arrangement::kRuler / 2}, {Arrangement::kHeads + 200, Arrangement::kRuler / 2});
  EXPECT_EQ(Places(), (std::vector<Place>{{9, kBar, kBar}}));
  EXPECT_FALSE(session.song().loop);
}

TEST_F(ArrangementTest, ScrollingDuringADragKeepsWhereItBegan) {
  const juce::MouseWheelDetails along{-0.25f, 0.0f, false, true, false};  // 4 beats of 16 pixels.
  const auto drag = [&](juce::Point<int> from) {
    Press(from);
    const auto to = from.translated(64, 0);
    view.mouseDrag(Event(to, from));
    view.mouseWheelMove(Event(to, from), along);
    view.mouseDrag(Event(to, from));
    view.mouseUp(Event(to, from));
  };
  const auto from = Ruler(kBar);
  drag(from);
  EXPECT_EQ(session.song().loop, (Loop{kBar, 3 * kBar}));
  view.mouseWheelMove(Event({}, {}), {10.0f, 0.0f, false, true, false});
  drag(At(0, 1.5 * kBar));
  EXPECT_EQ(Places(), (std::vector<Place>{{9, 3 * kBar, kBar}}));
}

TEST_F(ArrangementTest, TheTopOneOfTwoIsTheOneToClick) {
  session.Edit("one over it", [](auto& song) {
    song.tracks[0].places.push_back({.clip = 9, .start = kBar + kBeat, .length = kBar});
  });
  Click(At(0, 1.5 * kBar));
  EXPECT_EQ(view.chosen()->place.start, kBar + kBeat);
}

TEST_F(ArrangementTest, DeletesAClipAndWhatOnlyItPlayed) {
  view.DeleteClip();  // None is chosen.
  EXPECT_EQ(session.undoes(), "two tracks");
  Click(At(0, 1.5 * kBar));
  view.DuplicateClip();
  EXPECT_EQ(Places(), (std::vector<Place>{{9, kBar, kBar}, {9, 2 * kBar, kBar}}));
  EXPECT_EQ(view.chosen()->place.start, 2 * kBar);
  EXPECT_EQ(session.undoes(), "Duplicate Clip");
  view.DeleteClip();
  EXPECT_EQ(Places(), (std::vector<Place>{{9, kBar, kBar}}));
  EXPECT_FALSE(view.chosen());
  EXPECT_EQ(session.song().tracks[0].clips.size(), 1u);
  EXPECT_EQ(session.undoes(), "Delete Clip");
  Click(At(0, 1.5 * kBar));
  view.DeleteClip();
  EXPECT_TRUE(Places().empty());
  EXPECT_TRUE(session.song().tracks[0].clips.empty());
}

TEST_F(ArrangementTest, ForgetsAClipThatHasGone) {
  Click(At(0, 1.5 * kBar));
  session.Edit("clearing", [](auto& song) { song.tracks[0].places.clear(); });
  EXPECT_FALSE(view.chosen());
  session.Undo();
  Press(At(0, 1.5 * kBar));  // As it is dragged, too.
  session.Undo();
  view.mouseDrag(Event(At(0, 3 * kBar), At(0, 1.5 * kBar)));
  view.mouseUp(Event(At(0, 3 * kBar), At(0, 1.5 * kBar)));
  EXPECT_EQ(session.undoes(), "");
}

TEST_F(ArrangementTest, AClickOnTheRulerGoesThere) {
  Click(Ruler(2 * kBar + 0.4 * kBeat));
  EXPECT_EQ(transport.position(), 2 * kBar);
  EXPECT_FALSE(session.song().loop);
  Click(Ruler(0.6 * kBeat));  // To the nearest beat.
  EXPECT_EQ(transport.position(), kBeat);
}

TEST_F(ArrangementTest, ADragAlongTheRulerIsTheLoop) {
  session.Edit("no loop", [](auto& song) { song.loops = false; });
  Drag(Ruler(4 * kBar), Ruler(2 * kBar + 0.2 * kBeat));  // Either way.
  EXPECT_EQ(session.song().loop, (Loop{2 * kBar, 4 * kBar}));
  EXPECT_TRUE(transport.looping());
  EXPECT_EQ(session.undoes(), "Set Loop");
  EXPECT_EQ(transport.position(), 0);
  Drag(Ruler(kBar), Ruler(kBar + 0.3 * kBeat));  // Which is no beat long.
  EXPECT_EQ(session.song().loop, (Loop{2 * kBar, 4 * kBar}));
  EXPECT_EQ(transport.position(), kBar);
}

TEST_F(ArrangementTest, TheLoopMovesByItsMiddle) {
  Drag(Ruler(2 * kBar), Ruler(4 * kBar));
  transport.Play();
  Drag(Ruler(3 * kBar), Ruler(5 * kBar + 0.2 * kBeat));
  EXPECT_EQ(session.song().loop, (Loop{4 * kBar, 6 * kBar}));
  EXPECT_EQ(session.undoes(), "Move Loop");
  EXPECT_TRUE(transport.playing());
  Drag(Ruler(5 * kBar), Ruler(0));  // No further than the start, and as long as it was.
  EXPECT_EQ(session.song().loop, (Loop{0, 2 * kBar}));
  Drag(Ruler(kBar), Ruler(kBar + 2.25 * kBeat), juce::ModifierKeys::altModifier);
  EXPECT_EQ(session.song().loop, (Loop{9 * kBeat / 4, 2 * kBar + 9 * kBeat / 4}));
  session.Undo();
  EXPECT_EQ(session.song().loop, (Loop{0, 2 * kBar}));
  session.Undo();
  EXPECT_EQ(session.song().loop, (Loop{4 * kBar, 6 * kBar}));
}

TEST_F(ArrangementTest, TheLoopStretchesByEitherEnd) {
  Drag(Ruler(2 * kBar), Ruler(4 * kBar));
  const auto start = [&] { return Ruler(session.song().loop->start).translated(3, 0); };
  const auto end = [&] { return Ruler(session.song().loop->end).translated(-3, 0); };
  Drag(end(), Ruler(6 * kBar));
  EXPECT_EQ(session.song().loop, (Loop{2 * kBar, 6 * kBar}));
  EXPECT_EQ(session.undoes(), "Resize Loop");
  Drag(start(), Ruler(kBar));
  EXPECT_EQ(session.song().loop, (Loop{kBar, 6 * kBar}));
  // Neither goes past the other.
  Drag(start(), Ruler(9 * kBar));
  EXPECT_EQ(session.song().loop, (Loop{6 * kBar - kBeat, 6 * kBar}));
  session.Undo();
  Drag(end(), Ruler(0));
  EXPECT_EQ(session.song().loop, (Loop{kBar, kBar + kBeat}));
  Drag(start(), Ruler(9 * kBar), juce::ModifierKeys::altModifier);
  EXPECT_EQ(session.song().loop, (Loop{kBar + kBeat - engine::kShortestLoop, kBar + kBeat}));
}

TEST_F(ArrangementTest, OutsideTheLoopADragDrawsAnotherAndAClickInItGoesThere) {
  Drag(Ruler(2 * kBar), Ruler(4 * kBar));
  Click(Ruler(3 * kBar));
  EXPECT_EQ(transport.position(), 3 * kBar);
  EXPECT_EQ(session.undoes(), "Set Loop");
  Drag(Ruler(4 * kBar), Ruler(5 * kBar));  // Right after its end.
  EXPECT_EQ(session.song().loop, (Loop{4 * kBar, 5 * kBar}));
  Drag(Ruler(4.5 * kBar), Ruler(7 * kBar), juce::ModifierKeys::shiftModifier);
  EXPECT_EQ(session.song().loop, (Loop{4 * kBar, 5 * kBar}));
  EXPECT_TRUE(view.selection());
}

TEST_F(ArrangementTest, MovingALoopThatIsOffTurnsItOn) {
  Drag(Ruler(2 * kBar), Ruler(4 * kBar));
  transport.SetLooping(false);
  Drag(Ruler(3 * kBar), Ruler(4 * kBar));
  EXPECT_EQ(session.song().loop, (Loop{3 * kBar, 5 * kBar}));
  EXPECT_TRUE(transport.looping());
}

TEST_F(ArrangementTest, ADragWhereThereIsNoClipSelectsTime) {
  Drag(At(0, 5 * kBar), At(1, 3 * kBar + 0.2 * kBeat));  // Either way.
  EXPECT_EQ(view.selection(), (Loop{3 * kBar, 5 * kBar}));
  Drag(At(4, kBar), At(4, 2 * kBar));  // Under the tracks too.
  EXPECT_EQ(view.selection(), (Loop{kBar, 2 * kBar}));
  Drag(At(0, 3 * kBar), At(0, 3 * kBar + 2.25 * kBeat), juce::ModifierKeys::altModifier);
  EXPECT_EQ(view.selection(), (Loop{3 * kBar, 3 * kBar + 9 * kBeat / 4}));
  EXPECT_EQ(session.undoes(), "two tracks");  // None is an edit.
  EXPECT_FALSE(session.song().loop);
}

TEST_F(ArrangementTest, WithShiftItDoesOverAClipAndTheRuler) {
  constexpr int kShift = juce::ModifierKeys::shiftModifier;
  Drag(At(0, 1.5 * kBar), At(0, 3 * kBar), kShift);
  EXPECT_EQ(view.selection(), (Loop{3 * kBar / 2, 3 * kBar}));
  EXPECT_FALSE(view.chosen());
  Click(At(0, 1.5 * kBar));
  Drag(Ruler(kBar), Ruler(2 * kBar), kShift);
  EXPECT_EQ(view.selection(), (Loop{kBar, 2 * kBar}));
  EXPECT_FALSE(view.chosen());  // So that Delete isn't about a clip any more.
  EXPECT_EQ(transport.position(), 0);
  EXPECT_EQ(session.undoes(), "two tracks");
}

TEST_F(ArrangementTest, AClickOnATrackSelectsNothing) {
  const auto select = [&] {
    Drag(At(0, 3 * kBar), At(0, 5 * kBar));
    ASSERT_TRUE(view.selection());
  };
  select();
  Click(Ruler(kBar));  // To hear it from there.
  Drag(Ruler(kBar), Ruler(2 * kBar));
  ClickHead(1);  // Nor does choosing a track, or adding one.
  ClickHead(3);
  EXPECT_EQ(view.selection(), (Loop{3 * kBar, 5 * kBar}));
  Click(At(0, 4 * kBar));
  EXPECT_FALSE(view.selection());
  select();
  Click(At(0, 1.5 * kBar));
  EXPECT_FALSE(view.selection());
  // A shaky one, though it is over the middle of a beat.
  Drag(At(0, 3 * kBar).translated(7, 0), At(0, 3 * kBar).translated(10, 0));
  EXPECT_FALSE(view.selection());
  Drag(At(0, 3 * kBar), At(0, 3 * kBar).translated(5, 0));  // Which is no beat long.
  EXPECT_FALSE(view.selection());
}

TEST_F(ArrangementTest, ADragBackToWhereItBeganSelectsNothing) {
  const auto from = At(0, 3 * kBar);
  Press(from);
  view.mouseDrag(Event(At(0, 5 * kBar), from));
  EXPECT_TRUE(view.selection());
  view.mouseDrag(Event(from, from));
  EXPECT_FALSE(view.selection());
}

TEST_F(ArrangementTest, ASelectionGoesWithItsSongButNotWithAnEdit) {
  Drag(At(0, 3 * kBar), At(0, 5 * kBar));
  session.Edit("naming", [](auto& song) { song.tracks[0].name = "Bass"; });
  EXPECT_TRUE(view.selection());
  session.New();
  EXPECT_FALSE(view.selection());
}

TEST_F(ArrangementTest, StaysWhileTimeIsSelected) {
  transport.Play();
  const auto from = At(0, 3 * kBar), to = At(0, 5 * kBar);
  Press(from);
  view.mouseDrag(Event(to, from));
  transport.GoTo(100 * kBar);
  view.Tick();
  EXPECT_EQ(view.TickAt(Arrangement::kHeads), 0);
  view.mouseUp(Event(to, from));
  view.Tick();
  EXPECT_EQ(view.TickAt(Arrangement::kHeads), 100 * kBar);
}

TEST_F(ArrangementTest, SnapsToTheBeatsOfTheTimeSignature) {
  session.Edit("6/8", [](auto& song) { song.meters = {{0, 6, 8}}; });
  Click(Ruler(1.6 * kBeat));
  EXPECT_EQ(transport.position(), 1.5 * kBeat);
}

TEST_F(ArrangementTest, ZoomsAroundTheMiddleAndNoFurtherThanItCanShow) {
  const int middle = Arrangement::kHeads + 320;
  view.Zoom(2);
  EXPECT_EQ(view.TickAt(middle), 20 * kBeat);
  EXPECT_EQ(view.XOf(21 * kBeat) - view.XOf(20 * kBeat), 32);
  for (int i = 0; i < 20; ++i) view.Zoom(2);
  EXPECT_EQ(view.XOf(21 * kBeat) - view.XOf(20 * kBeat), Arrangement::kNearest);
  for (int i = 0; i < 20; ++i) view.Zoom(0.5);
  EXPECT_EQ(view.XOf(0), Arrangement::kHeads);  // Nothing is before the start.
  EXPECT_EQ(view.XOf(kBeat) - view.XOf(0), Arrangement::kFarthest);
}

TEST_F(ArrangementTest, FollowsTheSongAsItPlays) {
  transport.GoTo(100 * kBar + kBeat);
  view.Tick();
  EXPECT_EQ(view.TickAt(Arrangement::kHeads), 0);
  transport.Play();
  view.Tick();
  EXPECT_EQ(view.TickAt(Arrangement::kHeads), 100 * kBar);
  transport.GoTo(0);
  view.Tick();
  EXPECT_EQ(view.TickAt(Arrangement::kHeads), 0);
}

TEST_F(ArrangementTest, ButNotWhileThePlayerLooksElsewhere) {
  const auto left = [&] { return view.TickAt(Arrangement::kHeads); };
  const auto look = [&](float by) {
    view.mouseWheelMove(Event({}, {}), {by, 0.0f, false, true, false});
    view.Tick();
  };
  transport.Play();
  look(-10);
  EXPECT_GT(left(), 10 * kBar);
  look(10);  // Back to it, and it is followed again.
  EXPECT_EQ(left(), 0);
  transport.GoTo(100 * kBar);
  view.Tick();
  EXPECT_EQ(left(), 100 * kBar);
  look(-10);
  const double there = left();
  transport.Stop();
  view.Tick();
  EXPECT_EQ(left(), there);
  transport.Play();
  view.Tick();
  EXPECT_EQ(left(), 100 * kBar);
}

TEST_F(ArrangementTest, ZoomingInElsewhereIsLookingElsewhere) {
  transport.Play();
  const int right = Arrangement::kHeads + 600;
  const double there = view.TickAt(right);
  view.mouseWheelMove(Event({right, 50}, {right, 50}, juce::ModifierKeys::commandModifier),
                      {0.0f, 2.0f, false, true, false});
  view.Tick();
  EXPECT_NEAR(view.TickAt(right), there, 1);
  view.Zoom(0.25);
  view.Tick();
  view.mouseMagnify(Event({right, 50}, {right, 50}), 4.0f);
  const double left = view.TickAt(Arrangement::kHeads);
  EXPECT_GT(left, 0);
  view.Tick();
  EXPECT_EQ(view.TickAt(Arrangement::kHeads), left);
}

TEST_F(ArrangementTest, FollowsTheSongThroughABarThatDoesNotFit) {
  session.Edit("12/4", [](auto& song) { song.meters = {{0, 12, 4}}; });
  for (int i = 0; i < 3; ++i) view.Zoom(2);
  transport.GoTo(11 * kBeat);
  transport.Play();
  view.Tick();
  EXPECT_GE(view.XOf(11 * kBeat), Arrangement::kHeads);
  EXPECT_LT(view.XOf(11 * kBeat), view.getWidth());
}

TEST_F(ArrangementTest, TheWheelScrollsAlongAndDown) {
  const juce::MouseWheelDetails along{-0.25f, 0.0f, false, true, false};
  const juce::MouseWheelDetails down{0.0f, -10.0f, false, true, false};
  view.mouseWheelMove(Event({}, {}), along);
  EXPECT_GT(view.TickAt(Arrangement::kHeads), 0);
  view.mouseWheelMove(Event({}, {}), down);  // As there is room for all of the tracks.
  ClickHead(1);
  EXPECT_EQ(session.track(), 2);
  for (int i = 0; i < 6; ++i) session.AddTrack();
  view.mouseWheelMove(Event({}, {}),
                      down);  // 8 tracks, the mix and the place for another, 5 at a time.
  ClickHead(2);
  EXPECT_EQ(session.track(), session.song().tracks[7].id);
}

TEST_F(ArrangementTest, ALaneIsBetweenItsTrackAndTheNext) {
  EXPECT_EQ(LaneOf(1), nullptr);
  OpenLane(1);
  auto* const lane = LaneOf(1);
  ASSERT_NE(lane, nullptr);
  EXPECT_EQ(view.getLocalArea(lane, lane->getLocalBounds()),
            juce::Rectangle(Arrangement::kHeads, Arrangement::kRuler + Arrangement::kRow, 640,
                            Arrangement::kRow));
  view.setVisible(true);
  EXPECT_EQ(view.getComponentAt(At(1, kBar)), lane);
  EXPECT_EQ(view.getComponentAt(At(0, kBar)), &view);
  EXPECT_EQ(view.getComponentAt(At(2, kBar)), &view);
  Click(At(2, 1.5 * kBar));  // The second track is a row further down.
  EXPECT_EQ(view.chosen(), (Arrangement::Chosen{2, {9, kBar, kBar}}));
  // The line through beat 5 of the arrangement is there in the lane.
  EXPECT_EQ(view.getLocalPoint(lane, lane->PlaceOf({5 * kBeat, 0.0f})).x, view.XOf(5 * kBeat));
  OpenLane(1);  // Which closes it.
  EXPECT_EQ(LaneOf(1), nullptr);
  Click(At(1, 1.5 * kBar));
  EXPECT_EQ(view.chosen()->track, 2);
}

TEST_F(ArrangementTest, ALaneScrollsWithItsTrack) {
  OpenLane(1);
  auto& lane = *LaneOf(1);
  const auto event = [&] { return Event({}, {}).getEventRelativeTo(&lane); };
  lane.mouseWheelMove(event(), {-0.25f, 0.0f, false, true, false});
  EXPECT_GT(view.TickAt(Arrangement::kHeads), 0);
  EXPECT_EQ(view.getLocalPoint(&lane, lane.PlaceOf({9 * kBeat, 0.0f})).x, view.XOf(9 * kBeat));
  session.AddTrack();
  // 3 tracks, a lane, the mix and the place for another track, 5 at a time.
  lane.mouseWheelMove(event(), {0.0f, -10.0f, false, true, false});
  EXPECT_EQ(view.getLocalPoint(&lane, juce::Point<int>()).y, Arrangement::kRuler);
  lane.mouseMagnify(event(), 2.0f);
  EXPECT_EQ(view.XOf(kBeat) - view.XOf(0), 32);
}

// Or Delete would take the one that the player isn't looking at.
TEST_F(ArrangementTest, APointAndAClipAreNotBothChosen) {
  OpenLane(1);
  OpenLane(2);
  const auto press = [&](int track) {
    auto& lane = *LaneOf(track);
    const auto event = Event(At(0, 0), At(0, 0)).getEventRelativeTo(&lane);
    const auto at = lane.PlaceOf({8 * kBeat, 0.0f}).toFloat();
    lane.mouseDown(event.withNewPosition(at));
    lane.mouseUp(event.withNewPosition(at));
  };
  Click(At(0, 1.5 * kBar));
  EXPECT_FALSE(view.point());
  press(1);
  EXPECT_TRUE(view.point());
  EXPECT_FALSE(view.chosen());
  press(2);
  EXPECT_FALSE(LaneOf(1)->chosen());
  EXPECT_TRUE(LaneOf(2)->chosen());
  Click(At(0, 1.5 * kBar));
  EXPECT_FALSE(view.point());
  press(1);
  ClickHead(3);
  EXPECT_FALSE(view.point());
  press(1);
  EXPECT_EQ(session.song().tracks[0].curves.volume.size(), 1u);
  view.DeletePoint();
  EXPECT_FALSE(view.point());
  EXPECT_TRUE(session.song().tracks[0].curves.volume.empty());
  EXPECT_EQ(session.song().tracks[1].curves.volume.size(), 1u);
}

TEST_F(ArrangementTest, SelectingTimeUnchoosesAPoint) {
  OpenLane(1);
  auto& lane = *LaneOf(1);
  const auto event = Event(At(0, 0), At(0, 0)).getEventRelativeTo(&lane);
  lane.mouseDown(event);
  lane.mouseUp(event);
  ASSERT_TRUE(view.point());
  Drag(Ruler(kBar), Ruler(2 * kBar), juce::ModifierKeys::shiftModifier);
  ASSERT_TRUE(view.selection());
  EXPECT_FALSE(view.point());
}

// The click that takes hold of it chooses its track, which may scroll.
TEST_F(ArrangementTest, APointStaysAsLoudWhenItsTrackScrollsIntoSight) {
  for (int i = 0; i < 6; ++i) session.AddTrack();
  OpenLane(1);
  session.Edit("a curve", [](auto& song) { song.tracks[0].curves.volume = {{kBar, -30.0f}}; });
  auto& lane = *LaneOf(1);
  view.mouseWheelMove(Event(At(0, 0), At(0, 0)),
                      {0.0f, -static_cast<float>(Arrangement::kRow) / 256, false, true, false});
  const int top = lane.getY();
  ASSERT_LT(top, Arrangement::kRow);
  const auto on = lane.PlaceOf({kBar, -30.0f});
  const auto event = Event(At(0, 0), At(0, 0)).getEventRelativeTo(&lane);
  lane.mouseDown(event.withNewPosition(on));
  const int by = lane.getY() - top;
  ASSERT_GT(by, 0);
  const auto still = on.translated(0, -by);
  const juce::MouseEvent moved{event.source,
                               still.toFloat(),
                               event.mods,
                               0.0f,
                               0.0f,
                               0.0f,
                               0.0f,
                               0.0f,
                               &lane,
                               &lane,
                               event.eventTime,
                               still.translated(-10, 0).toFloat(),
                               event.eventTime,
                               1,
                               true};
  lane.mouseDrag(moved);
  EXPECT_EQ(lane.curve()[0].value, -30.0f);
}

TEST_F(ArrangementTest, ALaneGoesWithItsTrackAndItsSong) {
  OpenLane(1);
  session.Select(1);
  session.DeleteTrack();
  EXPECT_EQ(LaneOf(1), nullptr);
  session.Undo();
  EXPECT_NE(LaneOf(1), nullptr);
  session.New();
  ASSERT_EQ(session.song().tracks[0].id, 1);
  EXPECT_EQ(LaneOf(1), nullptr);
}

TEST_F(ArrangementTest, TheMixHasALaneUnderTheTracks) {
  const auto* const head = view.findChildWithID("heads")->findChildWithID("mix");
  dynamic_cast<juce::Button&>(*head->findChildWithID("automation")).onClick();
  auto* const lane = LaneOf(engine::kMix);
  ASSERT_NE(lane, nullptr);
  EXPECT_EQ(view.getLocalPoint(lane, juce::Point<int>()),
            juce::Point(Arrangement::kHeads, Arrangement::kRuler + 3 * Arrangement::kRow));
  const auto at = lane->PlaceOf({kBar, -6.0f});
  lane->mouseDown(Event(at, at));
  lane->mouseUp(Event(at, at));
  EXPECT_EQ(session.song().curves.volume.size(), 1u);
  EXPECT_EQ(session.track(), 1);
  EXPECT_TRUE(view.point());
  view.DeletePoint();
  EXPECT_TRUE(session.song().curves.volume.empty());
}

// It is only that of a lane that shows one of its knobs, or another, and a closed one stays so.
TEST_F(ArrangementTest, AnOpenLaneShowsTheKnobThatIsTouched) {
  session.Edit("plug-ins", [](auto& song) {
    const project::Plugin plugin{"VST3", "Echo", "", 0, {}};
    song.tracks[0].instrument = plugin;
    song.tracks[0].effects = {{7, plugin}};
    song.effects = {{8, plugin}};
  });
  using Kind = Target::Kind;
  const auto touch = [&](int plugin, const char* parameter) {
    session.on_touched(plugin, parameter);
    view.Tick();
  };
  const auto shown = [&](int track) { return LaneOf(track)->target(); };
  touch(7, "time");
  EXPECT_EQ(LaneOf(1), nullptr);
  OpenLane(1);
  OpenLane(2);
  EXPECT_EQ(shown(1), Target());
  touch(7, "time");
  EXPECT_EQ(shown(1), (Target{Kind::kParameter, 7, "time"}));
  touch(1, "cutoff");
  EXPECT_EQ(shown(1), (Target{Kind::kParameter, 1, "cutoff"}));
  touch(8, "most");
  EXPECT_EQ(shown(1), (Target{Kind::kParameter, 1, "cutoff"}));
  EXPECT_EQ(shown(2), Target());
  const auto* const head = view.findChildWithID("heads")->findChildWithID("mix");
  dynamic_cast<juce::Button&>(*head->findChildWithID("automation")).onClick();
  touch(8, "most");
  EXPECT_EQ(shown(engine::kMix), (Target{Kind::kParameter, 8, "most"}));
  EXPECT_EQ(session.undoes(), "plug-ins");
}

// As those of a preset are.
TEST_F(ArrangementTest, SeveralKnobsAtOnceChangeNoLane) {
  session.Edit("a plug-in", [](auto& song) {
    song.tracks[0].instrument = project::Plugin{"VST3", "Moono", "", 0, {}};
  });
  OpenLane(1);
  for (const char* const each : {"cutoff", "level"}) session.on_touched(1, each);
  view.Tick();
  EXPECT_EQ(LaneOf(1)->target(), Target());
  for (int i = 0; i < 2; ++i) session.on_touched(1, "cutoff");
  view.Tick();
  EXPECT_EQ(LaneOf(1)->target().parameter, "cutoff");
}

TEST_F(ArrangementTest, ALaneStaysWhileAPointInItIsHeld) {
  session.Edit("a plug-in", [](auto& song) {
    song.tracks[0].instrument = project::Plugin{"VST3", "Moono", "", 0, {}};
  });
  OpenLane(1);
  auto& lane = *LaneOf(1);
  const juce::Point at{lane.getWidth() / 2, lane.getHeight() / 2};
  lane.mouseDown(Event(at, at));
  session.on_touched(1, "cutoff");
  view.Tick();
  lane.mouseUp(Event(at, at));
  EXPECT_EQ(lane.target(), Target());
  EXPECT_EQ(session.song().tracks[0].curves.volume.size(), 1u);
}

TEST_F(ArrangementTest, ATrackThatComesOrIsChosenIsInSightWithItsLane) {
  for (int i = 0; i < 4; ++i) session.AddTrack();
  const int last = session.track();
  session.Select(1);
  OpenLane(last);
  session.Select(last);
  EXPECT_EQ(view.getLocalPoint(LaneOf(last), juce::Point<int>()).y,
            Arrangement::kRuler + 4 * Arrangement::kRow);
}

TEST_F(ArrangementTest, ATrackThatComesOrIsChosenIsInSight) {
  for (int i = 0; i < 6; ++i) session.AddTrack();
  ClickHead(4);  // The last one that shows.
  EXPECT_EQ(session.track(), session.song().tracks[7].id);
  session.Select(2);
  ClickHead(0);
  EXPECT_EQ(session.track(), 2);
}

TEST_F(ArrangementTest, HidesANoteThatBeganBeforeItsPlaceAsItIsNotHeard) {
  const auto shot = [&](const std::vector<Note>& notes) {
    session.Edit("notes", [&](auto& song) {
      song.tracks[0].clips[0].notes = notes;
      song.tracks[0].places[0].offset = kBeat;
    });
    return view.createComponentSnapshot(view.getLocalBounds());
  };
  const auto same = [](const juce::Image& a, const juce::Image& b) {
    for (int y = 0; y < a.getHeight(); ++y)
      for (int x = 0; x < a.getWidth(); ++x)
        if (a.getPixelAt(x, y) != b.getPixelAt(x, y)) return false;
    return true;
  };
  // It ends before the clip comes round again.
  session.Edit("shorter", [](auto& song) { song.tracks[0].places[0].length = 3 * kBeat; });
  const Note heard{2 * kBeat, 9};
  EXPECT_TRUE(same(shot({heard}), shot({heard, {0, 2 * kBeat - 1}})));
  EXPECT_FALSE(same(shot({heard}), shot({heard, {kBeat, 2 * kBeat - 1}})));
}

TEST_F(ArrangementTest, ShowsNotesWhereTheyAre) {
  const auto differs = [&](const juce::Image& a, const juce::Image& b) {
    juce::Rectangle<int> area;
    for (int y = 0; y < a.getHeight(); ++y)
      for (int x = 0; x < a.getWidth(); ++x)
        if (a.getPixelAt(x, y) != b.getPixelAt(x, y)) area = area.getUnion({x, y, 1, 1});
    return area;
  };
  const auto shot = [&] { return view.createComponentSnapshot(view.getLocalBounds()); };
  const auto before = shot();
  session.Edit("a note", [](auto& song) {
    song.tracks[1].clips[0].notes = std::vector<Note>{{0, 9}, {2 * kBeat, kBeat}};
  });
  const auto changed = differs(before, shot());
  EXPECT_FALSE(changed.isEmpty());
  EXPECT_GE(changed.getX(), At(1, kBar).x);
  EXPECT_LE(changed.getRight(), At(1, 2 * kBar).x);
  EXPECT_GE(changed.getY(), At(1, 0).y - Arrangement::kRow / 2);
  EXPECT_LE(changed.getBottom(), At(1, 0).y + Arrangement::kRow / 2);
}

juce::Image Shot(juce::Component& of) { return of.createComponentSnapshot(of.getLocalBounds()); }

// It is the one that the keys play.
TEST_F(ArrangementTest, ATrackIsLessLitWhileTheMainOneIsChosen) {
  const auto shot = [&](int track) {
    session.Select(track);
    return Shot(view);
  };
  const auto other = shot(2), chosen = shot(1), behind = shot(engine::kMix);
  for (const int x : {6, Arrangement::kHeads + 3}) {  // Its head, its row.
    const auto at = [&](const juce::Image& image) {
      return image.getPixelAt(x, At(0, 0).y + 3).getBrightness();
    };
    EXPECT_GT(at(behind), at(other)) << x;
    EXPECT_LT(at(behind), at(chosen)) << x;
  }
}

// Where they differ, between these columns.
juce::Rectangle<int> Changed(const juce::Image& a, const juce::Image& b, int from = 0,
                             int to = 1 << 20) {
  juce::Rectangle<int> area;
  for (int y = 0; y < a.getHeight(); ++y)
    for (int x = from; x < std::min(to, a.getWidth()); ++x)
      if (a.getPixelAt(x, y) != b.getPixelAt(x, y)) area = area.getUnion({x, y, 1, 1});
  return area;
}

TEST_F(ArrangementTest, AClickOnAHeadChoosesNoClipThatIsUnderIt) {
  view.mouseWheelMove(Event({}, {}), {-0.375f, 0.0f, false, true, false});
  ASSERT_LT(view.XOf(kBar), Arrangement::kHeads - 10);
  Click({Arrangement::kHeads - 10, At(0, 0).y});
  EXPECT_FALSE(view.chosen());
}

TEST_F(ArrangementTest, AHandThatShakesDoesNotMoveAClip) {
  session.Edit("off the beat", [](auto& song) { song.tracks[0].places[0].start = 100; });
  const auto at = At(0, kBeat);
  Press(at);
  view.mouseDrag(Event(at, at));  // Too little to count as one.
  view.mouseUp(Event(at, at));
  EXPECT_EQ(Places()[0].start, 100);
  EXPECT_EQ(session.undoes(), "off the beat");
}

TEST_F(ArrangementTest, AnEditDoesNotScrollBackToTheTrack) {
  for (int i = 0; i < 6; ++i) session.AddTrack();
  session.Select(1);
  view.mouseWheelMove(Event({}, {}), {0.0f, -10.0f, false, true, false});
  session.Edit("renaming", [](auto& song) { song.tracks[0].name = "Lead"; });
  ClickHead(2);
  EXPECT_EQ(session.track(), session.song().tracks[7].id);
}

TEST_F(ArrangementTest, StaysWhileAClipOrTheLoopIsDragged) {
  transport.Play();
  for (const auto& [from, to] : {std::pair(At(0, 1.5 * kBar), At(0, 3 * kBar)),
                                 std::pair(Ruler(1.5 * kBar), Ruler(3 * kBar))}) {
    transport.GoTo(0);
    view.Tick();
    Press(from);
    view.mouseDrag(Event(to, from));
    transport.GoTo(100 * kBar);
    view.Tick();
    EXPECT_EQ(view.TickAt(Arrangement::kHeads), 0);
    view.mouseUp(Event(to, from));
    view.Tick();
    EXPECT_EQ(view.TickAt(Arrangement::kHeads), 100 * kBar);
  }
}

TEST_F(ArrangementTest, ShowsAClipAndALoopWhereTheyWouldBeAsTheyAreDragged) {
  for (const auto& [from, to] : {std::pair(At(0, 1.5 * kBar), At(0, 3.5 * kBar)),
                                 std::pair(At(0, 4 * kBar).translated(-3, 0), At(0, 6 * kBar)),
                                 std::pair(Ruler(kBar), Ruler(3 * kBar))}) {
    Press(from);
    const auto before = Shot(view);
    view.mouseDrag(Event(to, from));
    const auto during = Shot(view);
    view.mouseUp(Event(to, from));
    EXPECT_FALSE(Changed(before, during).isEmpty());
    EXPECT_TRUE(Changed(during, Shot(view)).isEmpty());
  }
}

TEST_F(ArrangementTest, ShowsWhatIsSelectedOnEveryTrack) {
  const auto from = At(0, 3 * kBar), to = At(0, 5 * kBar);
  Press(from);
  const auto before = Shot(view);
  view.mouseDrag(Event(to, from));
  const auto during = Shot(view);
  const auto body = view.getLocalBounds().withTrimmedTop(Arrangement::kRuler);
  EXPECT_EQ(Changed(before, during), body.withX(from.x).withRight(to.x));
  view.mouseUp(Event(to, from));
  EXPECT_TRUE(Changed(during, Shot(view)).isEmpty());
}

TEST_F(ArrangementTest, ShowsTheNotesOfEachRepeatAndHigherOnesHigher) {
  const auto shot = [&](const std::vector<Note>& notes) {
    session.Edit("notes", [&](auto& song) {
      song.tracks[0].clips[0].notes = notes;
      song.tracks[0].places[0].length = 3 * kBar;
    });
    return Shot(view);
  };
  const auto none = shot({});
  const auto some = shot({{0, kBeat, 60}, {2 * kBeat, kBeat, 71}});
  for (const int bar : {1, 2, 3}) {
    const int start = view.XOf(bar * kBar), half = view.XOf(bar * kBar + 2 * kBeat);
    const auto low = Changed(none, some, start, half);
    const auto high = Changed(none, some, half, view.XOf((bar + 1) * kBar));
    ASSERT_FALSE(low.isEmpty()) << bar;
    ASSERT_FALSE(high.isEmpty()) << bar;
    EXPECT_LT(high.getBottom(), low.getY()) << bar;
  }
}

TEST_F(ArrangementTest, ZoomsAroundThePointer) {
  const auto at = At(0, 10 * kBeat);
  view.mouseWheelMove(Event(at, at, juce::ModifierKeys::commandModifier),
                      {0.0f, 1.0f, false, true, false});
  EXPECT_EQ(view.TickAt(at.x), 10 * kBeat);
  EXPECT_EQ(view.XOf(kBeat) - view.XOf(0), 32);
  view.mouseMagnify(Event(at, at), 2);
  EXPECT_EQ(view.TickAt(at.x), 10 * kBeat);
  EXPECT_EQ(view.XOf(kBeat) - view.XOf(0), 64);
}

TEST_F(ArrangementTest, TheWheelScrollsAlongWithShift) {
  view.mouseWheelMove(Event({}, {}, juce::ModifierKeys::shiftModifier),
                      {0.0f, -0.25f, false, true, false});
  EXPECT_EQ(view.TickAt(Arrangement::kHeads), kBar);
}

TEST_F(ArrangementTest, SnapsNoFurtherThanTheNextTimeSignature) {
  session.Edit("cut short", [](auto& song) { song.meters = {{0, 3, 4}, {19 * kBeat / 4, 4, 4}}; });
  Click(Ruler(4.7 * kBeat));
  EXPECT_EQ(transport.position(), 4.75 * kBeat);
}

TEST_F(ArrangementTest, ThePointerSaysWhereAClipStretches) {
  const auto cursor = [&](juce::Point<int> at) {
    view.mouseMove(Event(at, at));
    return view.getMouseCursor();
  };
  EXPECT_TRUE(cursor(At(0, 2 * kBar).translated(-3, 0)) ==
              juce::MouseCursor::LeftRightResizeCursor);
  session.Edit("a loop", [](auto& song) { song.loop = {kBar, 3 * kBar}; });
  for (const auto& at : {Ruler(kBar).translated(3, 0), Ruler(3 * kBar).translated(-3, 0)})
    EXPECT_TRUE(cursor(at) == juce::MouseCursor::LeftRightResizeCursor);
  for (const auto& at : {Ruler(2 * kBar), Ruler(3 * kBar), Ruler(kBar).translated(-3, 0)})
    EXPECT_TRUE(cursor(at) == juce::MouseCursor::NormalCursor);
  EXPECT_TRUE(cursor(At(0, kBar).translated(3, 0)) == juce::MouseCursor::LeftRightResizeCursor);
  EXPECT_TRUE(cursor(At(0, 1.5 * kBar)) == juce::MouseCursor::NormalCursor);
}

TEST_F(ArrangementTest, TheLineIsWhereTheSongIsAndRedAsItRecords) {
  transport.on_change = [this] { view.Refresh(); };
  auto& line = *view.findChildWithID("line");
  transport.GoTo(2 * kBar);
  view.Tick();
  EXPECT_TRUE(line.isVisible());
  EXPECT_EQ(line.getX(), view.XOf(2 * kBar));
  const auto before = Shot(line);
  transport.Record();
  EXPECT_FALSE(Changed(before, Shot(line)).isEmpty());
  transport.Stop();
  EXPECT_TRUE(Changed(before, Shot(line)).isEmpty());
  view.mouseWheelMove(Event({}, {}), {-10.0f, 0.0f, false, true, false});
  view.Tick();
  EXPECT_FALSE(line.isVisible());  // Not over the heads.
}

TEST_F(ArrangementTest, AClickOnTheRulerLeavesTheTrack) {
  session.Select(2);
  Click(Ruler(kBar));
  EXPECT_EQ(session.track(), 2);
}

TEST_F(ArrangementTest, NothingMovesBeforeTheStartWithAltEither) {
  Drag(At(0, 1.5 * kBar), At(0, 0), juce::ModifierKeys::altModifier);
  EXPECT_EQ(Places()[0].start, 0);
}

TEST_F(ArrangementTest, TheGridHasTheBeatsOfTheTimeSignature) {
  const auto lined = [&](double tick) {
    const auto shot = Shot(view);
    const auto at = At(4, tick);
    return shot.getPixelAt(at.x, at.y) != shot.getPixelAt(at.x + 3, at.y);
  };
  EXPECT_TRUE(lined(kBeat));
  EXPECT_FALSE(lined(kBeat / 2));
  session.Edit("6/8", [](auto& song) { song.meters = {{0, 6, 8}}; });
  EXPECT_TRUE(lined(kBeat / 2));
}

TEST_F(ArrangementTest, ADoubleClickOpensTheNotesOfAClip) {
  EXPECT_FALSE(view.roll().isVisible());
  DoubleClick(At(1, 1.5 * kBar));
  EXPECT_TRUE(view.roll().isVisible());
  EXPECT_EQ(view.roll().getBounds(), view.getLocalBounds());
  EXPECT_EQ(view.roll().spot(), (Spot{2, {9, kBar, kBar}}));
  EXPECT_EQ(session.undoes(), "two tracks");
  view.ShowNotes(false);
  EXPECT_FALSE(view.roll().isVisible());
  view.ShowNotes(true);  // Of the clip that is chosen still.
  EXPECT_EQ(view.roll().spot(), (Spot{2, {9, kBar, kBar}}));
}

TEST_F(ArrangementTest, ABusGetsNoClip) {
  session.AddBus();
  const auto before = session.song();
  const int id = session.NewId();
  DoubleClick(At(before.tracks.size() - 1, kBeat));
  EXPECT_EQ(session.song(), before);
  EXPECT_FALSE(view.chosen());
  EXPECT_FALSE(view.roll().spot());
  EXPECT_EQ(session.NewId(), id + 1);  // Nor was one made, only to be refused.
}

TEST_F(ArrangementTest, ADoubleClickOnNothingMakesAClipOfABar) {
  session.Edit("3/4", [](auto& song) { song.meters = {{0, 3, 4}}; });
  DoubleClick(At(1, 10 * kBeat));
  EXPECT_EQ(session.undoes(), "Add Clip");
  const auto& track = session.song().tracks[1];
  ASSERT_EQ(track.clips.size(), 2u);
  EXPECT_EQ(track.clips[1].length, 3 * kBeat);
  EXPECT_EQ(track.places[1], (Place{track.clips[1].id, 9 * kBeat, 3 * kBeat}));
  EXPECT_EQ(view.roll().spot(), (Spot{2, track.places[1]}));
  session.Undo();
  EXPECT_FALSE(view.roll().isVisible());
}

TEST_F(ArrangementTest, ANewClipIsNoShorterThanOneCanBe) {
  session.Edit("1/64", [](auto& song) { song.meters = {{0, 1, 64}}; });
  DoubleClick(At(0, 0));
  EXPECT_EQ(session.undoes(), "Add Clip");
}

TEST_F(ArrangementTest, ANewClipFillsOnlyTheRoomBetweenOthers) {
  session.Edit("short ones",
               [](auto& song) { song.tracks[0].places = {{9, 0, kBeat}, {9, 3 * kBeat, kBeat}}; });
  DoubleClick(At(0, 2 * kBeat));
  ASSERT_EQ(Places().size(), 3u);
  EXPECT_EQ(Places()[2].start, kBeat);
  EXPECT_EQ(Places()[2].length, 2 * kBeat);
  session.Undo();
  EXPECT_FALSE(view.roll().isVisible());
}

TEST_F(ArrangementTest, ButNotOnTheRulerOrANameOrUnderTheTracks) {
  for (const auto at : {Ruler(3 * kBar), juce::Point<int>(10, At(0, 0).y), At(3, 3 * kBar)}) {
    DoubleClick(at);
    EXPECT_FALSE(view.roll().isVisible());
  }
  EXPECT_EQ(session.undoes(), "two tracks");
}

TEST_F(ArrangementTest, AClipThatGrewInTheRollIsStillChosen) {
  DoubleClick(At(0, 1.5 * kBar));
  session.Edit("growing", [](auto& song) { song.tracks[0].places[0].length = 2 * kBar; });
  view.ShowNotes(false);
  EXPECT_EQ(view.chosen(), (Arrangement::Chosen{1, {9, kBar, 2 * kBar}}));
}

TEST_F(ArrangementTest, UnlinksAClipFromItsOtherPlaces) {
  Click(At(0, 1.5 * kBar));
  EXPECT_FALSE(view.linked());
  view.UnlinkClip();
  EXPECT_EQ(session.undoes(), "two tracks");
  view.DuplicateClip();
  EXPECT_TRUE(view.linked());
  view.UnlinkClip();
  EXPECT_EQ(session.undoes(), "Make Clip Unique");
  EXPECT_FALSE(view.linked());
  const auto& track = session.song().tracks[0];
  ASSERT_EQ(track.clips.size(), 2u);
  const int id = track.clips[1].id;
  EXPECT_NE(id, 9);
  EXPECT_EQ(*track.clips[1].notes, *track.clips[0].notes);
  EXPECT_EQ(Places(), (std::vector<Place>{{9, kBar, kBar}, {id, 2 * kBar, kBar}}));
  EXPECT_EQ(view.chosen()->place, Places()[1]);
}

TEST_F(ArrangementTest, UnlinksTheClipThatIsOpen) {
  Click(At(0, 1.5 * kBar));
  view.DuplicateClip();
  view.ShowNotes(true);
  view.UnlinkClip();
  EXPECT_NE(Places()[1].clip, 9);
  EXPECT_EQ(view.roll().spot(), (Spot{1, Places()[1]}));
}

TEST_F(ArrangementTest, UnlinkingAndBackStaysAtThePlaceThatIsOpen) {
  session.Edit("more", [](auto& song) {
    song.tracks[0].clips.push_back({.id = 10, .name = "", .length = kBar});
    song.tracks[0].places = {{10, 0, kBar}, {9, 0, kBar}, {9, 2 * kBar, kBar}};
  });
  Click(At(0, kBeat));
  view.ShowNotes(true);
  ASSERT_EQ(view.roll().spot()->place.clip, 9);
  view.UnlinkClip();
  EXPECT_EQ(view.roll().spot()->place, Places()[1]);
  session.Undo();
  EXPECT_EQ(view.roll().spot()->place, (Place{9, 0, kBar}));
  session.Redo();
  EXPECT_EQ(view.roll().spot()->place, Places()[1]);
}

TEST_F(ArrangementTest, ABarsNumberSlidesUnderTheHeads) {
  const auto near = [&] {
    const auto shot = Shot(view);
    for (int y = 0; y < Arrangement::kRuler; ++y)
      for (int x = Arrangement::kHeads; x < Arrangement::kHeads + 8; ++x)
        if (shot.getPixelAt(x, y) != shot.getPixelAt(Arrangement::kHeads + 40, 1)) return true;
    return false;
  };
  view.mouseWheelMove(Event({}, {}), {-2.0f / 256, 0.0f, false, true, false});
  EXPECT_TRUE(near());
  view.mouseWheelMove(Event({}, {}), {-28.0f / 256, 0.0f, false, true, false});
  EXPECT_FALSE(near());
}

TEST_F(ArrangementTest, SlowScrollingIsNotRounded) {
  for (int i = 0; i < 40; ++i)
    view.mouseWheelMove(Event({}, {}), {-0.4f / 256, 0.0f, false, true, false});
  EXPECT_NEAR(view.TickAt(Arrangement::kHeads), kBeat, 1);
}

TEST_F(ArrangementTest, ZoomsTheNotesWhileTheyAreOpen) {
  DoubleClick(At(0, 1.5 * kBar));
  const int song = view.XOf(kBar), notes = view.roll().XOf(kBeat) - view.roll().XOf(0);
  view.Zoom(0.5);
  EXPECT_EQ(view.XOf(kBar), song);
  EXPECT_LT(view.roll().XOf(kBeat) - view.roll().XOf(0), notes);
}

TEST_F(ArrangementTest, TheLineOfTheNotesMovesToo) {
  DoubleClick(At(0, 1.5 * kBar));
  transport.GoTo(kBar + kBeat);
  view.Tick();
  EXPECT_EQ(view.roll().findChildWithID("line")->getX(), view.roll().XOf(kBeat));
}

std::vector<juce::String> Texts(const juce::PopupMenu& menu) {
  std::vector<juce::String> texts;
  for (juce::PopupMenu::MenuItemIterator each(menu, true); each.next();)
    if (!each.getItem().isSeparator)
      texts.push_back(each.getItem().text + (each.getItem().isEnabled ? "" : " (off)"));
  return texts;
}
void Pick(const juce::PopupMenu& menu, const juce::String& text) {
  for (juce::PopupMenu::MenuItemIterator each(menu, true); each.next();)
    if (each.getItem().text == text) return each.getItem().action();
  FAIL() << text;
}

TEST_F(ArrangementTest, AClipHasAMenu) {
  const auto at = At(1, kBar + kBeat);
  EXPECT_THAT(
      Texts(view.MenuAt(at)),
      testing::ElementsAre("Open Piano Roll", "Split Clip Here", "Duplicate Clip",
                           "Make Clip Unique (off)", "Bounce Clip to New Track", "Delete Clip"));
  EXPECT_EQ(view.chosen()->track, 2);
  Pick(view.MenuAt(at), "Duplicate Clip");
  EXPECT_EQ(session.song().tracks[1].places.size(), 2u);
  Pick(view.MenuAt(at), "Make Clip Unique");
  EXPECT_EQ(session.song().tracks[1].clips.size(), 2u);
  Pick(view.MenuAt(at), "Open Piano Roll");
  EXPECT_TRUE(view.roll().spot());
  view.ShowNotes(false);
  std::optional<Bounce> bounce;
  session.on_bounce = [&](const Bounce& what) { bounce = what; };
  const auto menu = view.MenuAt(at);
  Pick(menu, "Bounce Clip to New Track");
  session.Edit("a modulator", [](auto& song) { song.tracks[1].mover = true; });
  EXPECT_THAT(Texts(view.MenuAt(at)), testing::Contains("Bounce Clip to New Track (off)"));
  session.Undo();
  ASSERT_TRUE(bounce && view.chosen());
  EXPECT_EQ(bounce->track, view.chosen()->track);
  EXPECT_EQ(bounce->clip, view.chosen()->place);
  EXPECT_FALSE(bounce->in_place);
  Pick(view.MenuAt(at), "Delete Clip");
  EXPECT_EQ(session.song().tracks[1].places.size(), 1u);
  EXPECT_EQ(session.song().tracks[0].places.size(), 1u);
}

TEST_F(ArrangementTest, WhereThereIsNoClipItsMenuAddsOne) {
  const auto at = At(1, 2 * kBar + kBeat);
  EXPECT_THAT(Texts(view.MenuAt(at)),
              testing::ElementsAre("Add Clip", "Add MIDI Track", "Add Audio Track", "Add Bus"));
  Pick(view.MenuAt(at), "Add Clip");
  const auto& places = session.song().tracks[1].places;
  ASSERT_EQ(places.size(), 2u);
  EXPECT_EQ(places[1].start, 2 * kBar);
  EXPECT_EQ(places[1].length, kBar);
  EXPECT_EQ(session.undoes(), "Add Clip");
  EXPECT_FALSE(view.roll().spot());  // There may be more to add.
}

TEST_F(ArrangementTest, ABusOrNoTrackHasNoClipsToAdd) {
  session.AddBus();
  for (const size_t row : {2u, 4u})
    EXPECT_THAT(Texts(view.MenuAt(At(row, kBeat))),
                testing::ElementsAre("Add MIDI Track", "Add Audio Track", "Add Bus"))
        << row;
}

// Nobody can see one in a test, and it would wait for an answer.
TEST_F(ArrangementTest, ARightClickChoosesButMovesNothing) {
  std::vector<juce::Point<int>> opened;
  view.show = [&](juce::PopupMenu, juce::Point<int> at) { opened.push_back(at); };
  const auto before = session.song();
  constexpr int kRight = juce::ModifierKeys::rightButtonModifier;
  Drag(At(0, 3 * kBar), At(0, 4 * kBar));
  ASSERT_TRUE(view.selection());
  const auto at = At(1, kBar + kBeat);
  Drag(at, at.translated(200, 0), kRight);
  Drag({at.x, 5}, {at.x + 200, 5}, kRight);  // On the ruler.
  EXPECT_EQ(opened, std::vector{at});
  EXPECT_EQ(view.chosen()->track, 2);
  EXPECT_EQ(session.track(), 2);
  EXPECT_EQ(session.song(), before);
  EXPECT_EQ(transport.position(), 0);
  EXPECT_FALSE(view.selection());
  view.mouseDoubleClick(Event(At(1, 3 * kBar), At(1, 3 * kBar), kRight));
  EXPECT_EQ(session.song(), before);
  EXPECT_FALSE(view.roll().spot());
}

// From a menu, the chosen one may be anywhere.
TEST_F(ArrangementTest, ATrackIsRenamedWhereItCanBeSeen) {
  view.setSize(900, Arrangement::kRuler + 2 * Arrangement::kRow);
  for (int i = 0; i < 6; ++i) session.AddTrack();
  const int first = session.song().tracks[0].id;
  session.Select(first);
  juce::MouseWheelDetails down{0.0f, -9.0f, false, false, false};
  view.mouseWheelMove(Event(At(1, kBar), At(1, kBar)), down);
  auto& head = *view.heads().findChildWithID("track " + juce::String(first));
  ASSERT_LT(head.getBottom(), 1);
  view.RenameTrack();
  EXPECT_GE(head.getY(), 0);
  auto& name = dynamic_cast<juce::Label&>(*head.findChildWithID("name"));
  EXPECT_TRUE(name.isBeingEdited());
  name.hideEditor(true);
}

// A track of sound files, the first of which is a second long: two beats.
class AudioArrangementTest : public ArrangementTest {
 protected:
  AudioArrangementTest() {
    home.deleteRecursively();
    home.createDirectory();
    session.New();
    session.DeleteTrack();
    session.AddSounds({Sound("Hit.wav", 0.5f)}, 0, 4 * kBeat);
  }
  ~AudioArrangementTest() override { home.deleteRecursively(); }

  juce::File Sound(const juce::String& name, float level) const {
    const auto file = home.getChildFile(name);
    engine::testing::WriteSound(file, engine::testing::Ramp(8000, level, 0.0f, 1), 8000);
    return file;
  }
  const project::Track& Track(size_t i = 0) const { return session.song().tracks.at(i); }

  const juce::File home = juce::File(::testing::TempDir()).getChildFile("arrangement_audio");
};

TEST_F(AudioArrangementTest, MovesAndIsCutAtEitherEnd) {
  const int clip = Track().clips[0].id;
  Drag(At(0, 5 * kBeat), At(0, 7 * kBeat));
  EXPECT_EQ(Places()[0], (Place{.clip = clip, .start = 6 * kBeat, .length = 2 * kBeat}));
  Drag(At(0, 6 * kBeat).translated(2, 0), At(0, 7 * kBeat));
  EXPECT_EQ(Places()[0], (Place{.clip = clip, .start = 7 * kBeat, .length = kBeat, .from = 0.5}));
  // Back, but not to before its file begins.
  Drag(At(0, 7 * kBeat).translated(2, 0), At(0, 0));
  EXPECT_EQ(Places()[0], (Place{.clip = clip, .start = 6 * kBeat, .length = 2 * kBeat}));
  Drag(At(0, 8 * kBeat).translated(-2, 0), At(0, 7 * kBeat).translated(-2, 0));
  EXPECT_EQ(Places()[0], (Place{.clip = clip, .start = 6 * kBeat, .length = kBeat, .cut = true}));
  EXPECT_EQ(session.undoes(), "Resize Clip");
}

TEST_F(AudioArrangementTest, GoesRoundIfItIsDrawnPastItsEnd) {
  Drag(At(0, 6 * kBeat).translated(-2, 0), At(0, 12 * kBeat).translated(-2, 0));
  EXPECT_EQ(
      Places()[0],
      (Place{
          .clip = Track().clips[0].id, .start = 4 * kBeat, .length = 8 * kBeat, .repeats = true}));
}

// Which may be between two beats.
TEST_F(AudioArrangementTest, AnEdgeStopsAtTheEndOfItsFileToo) {
  session.Edit("slower", [](auto& song) { song.tempo = {{0, 150}}; });  // So it has 2.5 beats.
  const auto whole = Places()[0];
  ASSERT_EQ(whole.length, 5 * kBeat / 2);
  const auto end = At(0, 6.5 * kBeat).translated(-2, 0);
  Drag(end, end.translated(-40, 0));
  ASSERT_LT(Places()[0].length, whole.length);
  const auto cut = At(0, static_cast<double>(Places()[0].start + Places()[0].length));
  Drag(cut.translated(-2, 0), At(0, 6.4 * kBeat));
  EXPECT_EQ(Places()[0], whole);
}

TEST_F(AudioArrangementTest, ASplitSharesTheFile) {
  Click(At(0, 5 * kBeat));
  view.SplitClip(5 * kBeat);
  ASSERT_EQ(Track().clips.size(), 1u);
  const int clip = Track().clips[0].id;
  EXPECT_EQ(Places(),
            (std::vector<Place>{{.clip = clip, .start = 4 * kBeat, .length = kBeat, .cut = true},
                                {.clip = clip, .start = 5 * kBeat, .length = kBeat, .from = 0.5}}));
}

TEST_F(AudioArrangementTest, AVeryShortOneCanStillBeClickedAndMoved) {
  const auto click = home.getChildFile("Click.wav");
  engine::testing::WriteSound(click, engine::testing::Ramp(80, 0.5f, 0.0f, 1), 8000);
  session.AddSounds({click}, Track().id, 10 * kBeat);
  const auto at = At(0, 10 * kBeat).translated(3, 0);
  Click(at);
  ASSERT_TRUE(view.chosen());
  EXPECT_EQ(view.chosen()->place.start, 10 * kBeat);
  Drag(at, at.translated(At(0, 2 * kBeat).x - At(0, 0).x, 0));
  EXPECT_EQ(Places().back().start, 12 * kBeat);
}

TEST_F(AudioArrangementTest, HasNoNotesToOpen) {
  EXPECT_THAT(Texts(view.MenuAt(At(0, 5 * kBeat))),
              testing::ElementsAre("Split Clip Here", "Duplicate Clip", "Bounce Clip to New Track",
                                   "Delete Clip"));
  EXPECT_THAT(Texts(view.MenuAt(At(0, 9 * kBeat))),
              testing::ElementsAre("Add MIDI Track", "Add Audio Track", "Add Bus"));
  const auto before = session.song();
  const int id = session.NewId();
  DoubleClick(At(0, 9 * kBeat));
  DoubleClick(At(0, 5 * kBeat));
  EXPECT_EQ(session.NewId(), id + 1);
  EXPECT_EQ(session.song(), before);
  EXPECT_FALSE(view.roll().spot());
  EXPECT_TRUE(view.chosen());
  EXPECT_FALSE(view.has_notes());
  view.ShowNotes(true);
  EXPECT_FALSE(view.roll().spot());
  view.DuplicateClip();
  EXPECT_FALSE(view.linked());  // There is nothing in it to change.
}

TEST_F(AudioArrangementTest, FilesAreDroppedOnATrackOrUnderThem) {
  const juce::StringArray files{Sound("Kick.wav", 0.5f).getFullPathName()};
  EXPECT_TRUE(view.isInterestedInFileDrag(files));
  const auto on = At(0, 8 * kBeat).translated(3, 0);
  view.filesDropped(files, on.x, on.y);
  ASSERT_EQ(Places().size(), 2u);
  EXPECT_EQ(Places()[1].start, 8 * kBeat);  // The nearest.
  const auto under = At(3, 2 * kBeat);
  view.filesDropped(files, under.x, under.y);
  ASSERT_EQ(session.song().tracks.size(), 2u);
  EXPECT_EQ(Track(1).name, "Kick");
  EXPECT_EQ(Places(1)[0].start, 2 * kBeat);
  view.filesDropped(files, 10, on.y);  // On a name.
  EXPECT_EQ(Places()[2].start, 0);
}

TEST_F(AudioArrangementTest, FilesAreForTheSongAndNotForWhatIsOverIt) {
  const juce::StringArray files{Sound("Kick.wav", 0.5f).getFullPathName()};
  session.AddTrack();
  DoubleClick(At(1, kBeat));
  ASSERT_TRUE(view.roll().spot());
  EXPECT_FALSE(view.isInterestedInFileDrag(files));
  view.ShowNotes(false);
  view.Show(Layout::kMixer);
  view.filesDropped(files, 300, At(0, 0).y);  // Where no track can be seen.
  EXPECT_EQ(Places().size(), 1u);
  EXPECT_EQ(Track(2).name, "Kick");
  EXPECT_EQ(Places(2)[0].start, 0);
}

TEST_F(AudioArrangementTest, ShowsWhereFilesWouldGo) {
  const juce::StringArray files{home.getChildFile("Hit.wav").getFullPathName()};
  const auto before = Shot(view);
  const auto at = At(0, 12 * kBeat);
  view.fileDragEnter(files, at.x, at.y);
  const auto over = Shot(view);
  EXPECT_NE(over.getPixelAt(at.x, at.y), before.getPixelAt(at.x, at.y));
  view.fileDragExit(files);
  EXPECT_EQ(Shot(view).getPixelAt(at.x, at.y), before.getPixelAt(at.x, at.y));
  view.fileDragMove(files, at.x, at.y);
  view.filesDropped({}, at.x, at.y);
  EXPECT_EQ(Shot(view).getPixelAt(at.x, at.y), before.getPixelAt(at.x, at.y));
  // One with an instrument gets none, but a new one comes under them all.
  session.AddTrack();
  const auto notes = At(1, 12 * kBeat), under = At(2, 12 * kBeat);
  const auto without = Shot(view);
  view.fileDragMove(files, notes.x, notes.y);
  const auto shown = Shot(view);
  EXPECT_EQ(shown.getPixelAt(notes.x, notes.y), without.getPixelAt(notes.x, notes.y));
  EXPECT_NE(shown.getPixelAt(under.x, under.y), without.getPixelAt(under.x, under.y));
}

// As far up as it is loud, once its file has been read.
TEST_F(AudioArrangementTest, ShowsHowLoudItIsAndWhere) {
  // Silent, and then loud.
  auto audio = engine::testing::Ramp(8000, 0.0f, 0.0f, 1);
  for (int i = 4000; i < 8000; ++i) audio.setSample(0, i, 0.5f);
  const auto file = home.getChildFile("Late.wav");
  engine::testing::WriteSound(file, audio, 8000);
  session.AddSounds({file}, 0, 0);
  session.Select(Track().id);
  view.Zoom(4);
  view.mouseWheelMove(Event({600, 60}, {600, 60}), {100.0f, 0.0f, false, false, false});
  const auto height = [&](double tick) {
    const auto at = At(1, tick);
    const auto shot = Shot(view);
    const auto back = shot.getPixelAt(at.x, at.y + Arrangement::kRow / 2 - 5);
    int lit = 0;
    for (int y = at.y - Arrangement::kRow / 2 + 4; y < at.y; ++y)
      lit += shot.getPixelAt(at.x, y) != back;
    return lit;
  };
  for (int i = 0; i < 1000 && height(1.5 * kBeat) < 3; ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    view.Tick();
  }
  EXPECT_GE(height(1.5 * kBeat), Arrangement::kRow / 8);
  EXPECT_LE(height(0.5 * kBeat), 1);
  // So is each time round, and then the cut one.
  session.Edit("looping", [](auto& song) {
    song.tracks[1].places[0].length = 7 * kBeat;
    song.tracks[1].places[0].repeats = true;
  });
  for (const double round : {2.0, 4.0}) {
    EXPECT_EQ(height((round + 1.5) * kBeat), height(1.5 * kBeat)) << round;
    EXPECT_LE(height((round + 0.5) * kBeat), 1) << round;
  }
  EXPECT_LE(height(6.5 * kBeat), 1);
}

}  // namespace
}  // namespace studio
