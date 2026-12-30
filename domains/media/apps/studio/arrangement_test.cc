#include "domains/media/apps/studio/arrangement.h"

#include <gtest/gtest.h>

#include <vector>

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
  void Press(juce::Point<int> at) { view.mouseDown(Event(at, at)); }
  void Drag(juce::Point<int> from, juce::Point<int> to, int modifiers = 0) {
    Press(from);
    view.mouseDrag(Event(to, from, modifiers));
    view.mouseUp(Event(to, from, modifiers));
  }
  void Click(juce::Point<int> at) {
    Press(at);
    view.mouseUp(Event(at, at));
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
  audio::look::LookAndFeel look{audio::look::kRust};
  Arrangement view{session, transport};
};

TEST_F(ArrangementTest, EachPixelIsATick) {
  EXPECT_EQ(view.XOf(0), Arrangement::kHeads);
  EXPECT_EQ(view.XOf(kBeat), Arrangement::kHeads + 16);
  EXPECT_EQ(view.TickAt(Arrangement::kHeads + 32), 2 * kBeat);
}

TEST_F(ArrangementTest, AClickChoosesATrackAndItsClip) {
  Click({10, At(1, 0).y});
  EXPECT_EQ(session.track(), 2);
  EXPECT_FALSE(view.chosen());
  Click(At(0, 1.5 * kBar));
  EXPECT_EQ(session.track(), 1);
  EXPECT_EQ(view.chosen(), (Arrangement::Chosen{1, {9, kBar, kBar}}));
  Click(At(0, 3 * kBar));
  EXPECT_FALSE(view.chosen());
  EXPECT_EQ(session.undoes(), "two tracks");  // Neither is an edit.
}

TEST_F(ArrangementTest, UnderTheTracksIsAnother) {
  Click({10, At(2, 0).y});
  EXPECT_EQ(session.song().tracks.size(), 3u);
  EXPECT_EQ(session.track(), session.song().tracks[2].id);
  Click(At(3, kBar));  // But not where the clips would be.
  Click({10, At(4, 0).y});
  EXPECT_EQ(session.song().tracks.size(), 3u);
}

TEST_F(ArrangementTest, AClipMovesByBeats) {
  Drag(At(0, 1.5 * kBar), At(0, 1.5 * kBar + 2.3 * kBeat));
  EXPECT_EQ(Places(), (std::vector<Place>{{9, kBar + 2 * kBeat, kBar}}));
  EXPECT_EQ(Places(1), (std::vector<Place>{{9, kBar, kBar}}));
  EXPECT_EQ(session.undoes(), "moving a clip");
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

TEST_F(ArrangementTest, StretchingAClipRepeatsIt) {
  const auto edge = At(0, 2 * kBar).translated(-3, 0);
  Drag(edge, At(0, 5 * kBar));
  EXPECT_EQ(Places(), (std::vector<Place>{{9, kBar, 4 * kBar}}));
  EXPECT_EQ(session.undoes(), "stretching a clip");
  EXPECT_EQ(project::NotesOf(session.song().tracks[0]).size(), 4u);
  Drag(At(0, 5 * kBar).translated(-3, 0), At(0, 0));
  EXPECT_EQ(Places()[0].length, kBeat);  // The least.
}

TEST_F(ArrangementTest, PressingAClipDoesNotMoveIt) {
  session.Edit("off the beat", [](auto& song) { song.tracks[0].places[0].start = 100; });
  Click(At(0, kBeat));
  EXPECT_EQ(Places()[0].start, 100);
  EXPECT_EQ(session.undoes(), "off the beat");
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
  EXPECT_EQ(session.undoes(), "duplicating a clip");
  view.DeleteClip();
  EXPECT_EQ(Places(), (std::vector<Place>{{9, kBar, kBar}}));
  EXPECT_FALSE(view.chosen());
  EXPECT_EQ(session.song().tracks[0].clips.size(), 1u);
  EXPECT_EQ(session.undoes(), "deleting a clip");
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
  EXPECT_EQ(session.undoes(), "looping");
  EXPECT_EQ(transport.position(), 0);
  Drag(Ruler(kBar), Ruler(kBar + 0.3 * kBeat));  // Which is no beat long.
  EXPECT_EQ(session.song().loop, (Loop{2 * kBar, 4 * kBar}));
  EXPECT_EQ(transport.position(), kBar);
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

TEST_F(ArrangementTest, TheWheelScrollsAlongAndDown) {
  const juce::MouseWheelDetails along{-0.25f, 0.0f, false, true, false};
  const juce::MouseWheelDetails down{0.0f, -10.0f, false, true, false};
  view.mouseWheelMove(Event({}, {}), along);
  EXPECT_GT(view.TickAt(Arrangement::kHeads), 0);
  view.mouseWheelMove(Event({}, {}), down);  // As there is room for all of the tracks.
  Click({10, At(1, 0).y});
  EXPECT_EQ(session.track(), 2);
  for (int i = 0; i < 6; ++i) session.AddTrack();
  view.mouseWheelMove(Event({}, {}), down);  // 8 tracks and the place for another, 5 at a time.
  Click({10, At(3, 0).y});
  EXPECT_EQ(session.track(), session.song().tracks[7].id);
}

TEST_F(ArrangementTest, ATrackThatComesOrIsChosenIsInSight) {
  for (int i = 0; i < 6; ++i) session.AddTrack();
  Click({10, At(4, 0).y});  // The last one that shows.
  EXPECT_EQ(session.track(), session.song().tracks[7].id);
  session.Select(2);
  Click({10, At(0, 0).y});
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

}  // namespace
}  // namespace studio
