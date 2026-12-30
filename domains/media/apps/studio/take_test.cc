#include "domains/media/apps/studio/take.h"

#include <gtest/gtest.h>

#include <optional>
#include <vector>

namespace studio {
namespace {

using engine::Loop;
using engine::Note;
using engine::Tick;

constexpr Tick kBeat = engine::kTicksPerBeat, kBar = 4 * kBeat;

class TakeTest : public ::testing::Test {
 protected:
  void Press(double tick, int key = 60, int pass = 0, int track = 1) {
    take.Hear({track, tick, pass, juce::MidiMessage::noteOn(1, key, juce::uint8{90})}, loop);
  }
  void LetGo(double tick, int key = 60, int pass = 0, int track = 1) {
    take.Hear({track, tick, pass, juce::MidiMessage::noteOff(1, key)}, loop);
  }
  bool Write() {
    const auto edit = take.Write([this] { return ++last_id; });
    if (edit) edit(song);
    return edit != nullptr;
  }
  std::vector<Note> Notes(int track = 1) const {
    return project::NotesOf(*project::Find(song, track));
  }
  const project::Track& track() const { return song.tracks[0]; }

  std::optional<Loop> loop;
  int last_id = 10;
  project::Project song{{{"Track 1", {}, 1}, {"Track 2", {}, 2}}};
  Take take;
};

TEST_F(TakeTest, ANoteGoesWhereItWasPlayedInAClipOfItsBar) {
  EXPECT_FALSE(Write());
  Press(kBar + 100.4);
  EXPECT_FALSE(Write());  // Until it ends.
  LetGo(kBar + 299.6);
  ASSERT_TRUE(Write());
  EXPECT_EQ(Notes(), (std::vector<Note>{{kBar + 100, 200, 60, 90}}));
  ASSERT_EQ(track().places.size(), 1u);
  EXPECT_EQ(track().places[0], (project::Place{11, kBar, kBar}));
  EXPECT_EQ(track().clips[0].length, kBar);
  EXPECT_EQ(track().clips[0].name, "Track 1");
  EXPECT_FALSE(Write());
  EXPECT_TRUE(project::Valid(song));
}

TEST_F(TakeTest, TheClipGrowsBothWaysAndStaysOne) {
  Press(2 * kBar), LetGo(2 * kBar + 10);
  ASSERT_TRUE(Write());
  Press(3 * kBar + 5), LetGo(4 * kBar + 5);
  ASSERT_TRUE(Write());
  Press(7, 62), LetGo(9, 62);  // As a loop would.
  ASSERT_TRUE(Write());
  ASSERT_EQ(track().places.size(), 1u);
  EXPECT_EQ(track().places[0], (project::Place{11, 0, 5 * kBar}));
  EXPECT_EQ(Notes(), (std::vector<Note>{
                         {7, 2, 62, 90}, {2 * kBar, 10, 60, 90}, {3 * kBar + 5, kBar, 60, 90}}));
}

TEST_F(TakeTest, ANoteThatEndsWithItsBarNeedsNoMore) {
  Press(0), LetGo(kBar);
  ASSERT_TRUE(Write());
  EXPECT_EQ(track().places[0].length, kBar);
}

TEST_F(TakeTest, AClipIsNeverTooShortForASong) {
  song.meters = {{0, 1, 64}};
  Press(10), LetGo(40);
  ASSERT_TRUE(Write());
  EXPECT_EQ(track().places[0], (project::Place{11, 0, project::kShortestClip}));
  EXPECT_TRUE(project::Valid(song));
  EXPECT_EQ(Notes(), (std::vector<Note>{{10, 30, 60, 90}}));
}

TEST_F(TakeTest, FollowsTheTimeSignature) {
  song.meters = {{0, 3, 4}};
  Press(3 * kBeat), LetGo(4 * kBeat);
  ASSERT_TRUE(Write());
  EXPECT_EQ(track().places[0], (project::Place{11, 3 * kBeat, 3 * kBeat}));
}

TEST_F(TakeTest, RoundsOfALoopAddUpAndANoteEndsWithItsRound) {
  loop = Loop{0, kBar};
  Press(100, 60, 0), LetGo(200, 60, 0);
  Press(100, 64, 1), LetGo(200, 64, 1);
  Press(kBar - 100, 67, 1), LetGo(50, 67, 2);
  ASSERT_TRUE(Write());
  EXPECT_EQ(Notes(),
            (std::vector<Note>{{100, 100, 60, 90}, {100, 100, 64, 90}, {kBar - 100, 100, 67, 90}}));
  EXPECT_EQ(track().places.size(), 1u);
}

TEST_F(TakeTest, ANoteThatIsNotOnTheLoopEndsWhereItWasLetGo) {
  Press(100, 60, 0), LetGo(200, 60, 1);
  loop = Loop{0, kBar};
  Press(2 * kBar, 64, 1), LetGo(2 * kBar + 50, 64, 2);  // Past the loop.
  ASSERT_TRUE(Write());
  EXPECT_EQ(Notes(), (std::vector<Note>{{100, 100, 60, 90}, {2 * kBar, 50, 64, 90}}));
}

TEST_F(TakeTest, AHeldNoteEndsWithTheLoopThatItWentRound) {
  loop = Loop{0, kBar};
  Press(100, 60, 0), Press(200, 64, 0);
  loop = Loop{4 * kBar, 8 * kBar};
  LetGo(50, 60, 1);
  loop = {};
  LetGo(50, 64, 1);
  ASSERT_TRUE(Write());
  EXPECT_EQ(Notes(), (std::vector<Note>{{100, kBar - 100, 60, 90}, {200, kBar - 200, 64, 90}}));
}

TEST_F(TakeTest, OrWithTheOneThatCameMeanwhile) {
  Press(100, 60, 0);
  loop = Loop{0, kBar};
  LetGo(50, 60, 1);
  ASSERT_TRUE(Write());
  EXPECT_EQ(Notes(), (std::vector<Note>{{100, kBar - 100, 60, 90}}));
}

// The song is only known to be where the screen last showed it, which may be a round ago.
TEST_F(TakeTest, AKeyFromALaterRoundThanTheEndIsShort) {
  loop = Loop{0, kBar};
  Press(5, 60, 1);
  take.End(kBar - 10, 0, loop);
  ASSERT_TRUE(Write());
  EXPECT_EQ(Notes(), (std::vector<Note>{{5, 1, 60, 90}}));
}

TEST_F(TakeTest, EveryNoteHasSomeLength) {
  Press(100, 60), LetGo(100, 60);
  Press(300, 62), LetGo(200, 62);  // The end is where the screen was, which is a little behind.
  loop = Loop{0, kBar};
  Press(static_cast<double>(kBar) - 0.2, 64), LetGo(3, 64, 1);
  ASSERT_TRUE(Write());
  EXPECT_EQ(Notes(),
            (std::vector<Note>{{100, 1, 60, 90}, {300, 1, 62, 90}, {kBar - 1, 1, 64, 90}}));
  EXPECT_TRUE(project::Valid(song));
}

TEST_F(TakeTest, TheSameKeyAgainEndsTheFirst) {
  Press(100), Press(300), LetGo(400), LetGo(500);
  ASSERT_TRUE(Write());
  EXPECT_EQ(Notes(), (std::vector<Note>{{100, 200, 60, 90}, {300, 100, 60, 90}}));
}

TEST_F(TakeTest, EndingLetsGoOfEveryKey) {
  Press(100, 60), Press(200, 64), Press(300, 60, 0, 2);
  take.End(500, 0, loop);
  ASSERT_TRUE(Write());
  EXPECT_EQ(Notes(), (std::vector<Note>{{100, 400, 60, 90}, {200, 300, 64, 90}}));
  EXPECT_EQ(Notes(2), (std::vector<Note>{{300, 200, 60, 90}}));
  take.End(600, 0, loop);
  EXPECT_FALSE(Write());
}

TEST_F(TakeTest, OneTrackCanEndByItself) {
  Press(100, 60), Press(200, 60, 0, 2);
  take.End(300, 0, loop, 1);
  LetGo(400, 60);
  ASSERT_TRUE(Write());
  EXPECT_EQ(Notes(), (std::vector<Note>{{100, 200, 60, 90}}));
  EXPECT_TRUE(Notes(2).empty());
  LetGo(400, 60, 0, 2);
  ASSERT_TRUE(Write());
  EXPECT_EQ(Notes(2), (std::vector<Note>{{200, 200, 60, 90}}));
}

TEST_F(TakeTest, OnlyNotesAreKept) {
  take.Hear({1, 0, 0, juce::MidiMessage::pitchWheel(1, 9000)}, loop);
  take.Hear({1, 0, 0, juce::MidiMessage::controllerEvent(1, 64, 127)}, loop);
  take.End(500, 0, loop);
  EXPECT_FALSE(Write());
}

TEST_F(TakeTest, LeavesWhatWasThere) {
  song.tracks[0].clips = {
      {.id = 3, .name = "", .length = kBar, .notes = std::vector<Note>{{0, 50}}}};
  song.tracks[0].places = {{3, 0, kBar}};
  Press(100), LetGo(200);
  ASSERT_TRUE(Write());
  ASSERT_EQ(track().places.size(), 2u);
  EXPECT_EQ(Notes(), (std::vector<Note>{{0, 50}, {100, 100, 60, 90}}));
}

// The player can do anything to it meanwhile. What comes next goes in another, where it was played.
TEST_F(TakeTest, StartsAnotherClipIfThatOneIsNoLongerAsItWas) {
  const std::vector<std::function<void(project::Track&)>> changes{
      [](auto& track) { track.clips.clear(), track.places.clear(); },
      [](auto& track) { track.places.clear(); },
      [](auto& track) { track.places.push_back(track.places[0]); },
      [](auto& track) { track.places[0].length *= 2; },
      [](auto& track) { track.places[0].offset = 5; },
  };
  for (const auto& change : changes) {
    take = {};
    song.tracks[0].clips.clear();
    song.tracks[0].places.clear();
    Press(100), LetGo(200);
    ASSERT_TRUE(Write());
    change(song.tracks[0]);
    const auto clips = track().clips.size(), places = track().places.size();
    Press(300), LetGo(400);
    ASSERT_TRUE(Write());
    EXPECT_EQ(track().clips.size(), clips + 1);
    ASSERT_EQ(track().places.size(), places + 1);
    Press(500), LetGo(600);  // Which is the one from here on.
    ASSERT_TRUE(Write());
    EXPECT_EQ(track().clips.size(), clips + 1);
    EXPECT_EQ(track().clips.back().notes->size(), 2u);
    EXPECT_TRUE(project::Valid(song));
  }
}

TEST_F(TakeTest, AnEditCanBeMadeAgainAndOfATrackThatHasGone) {
  Press(100), LetGo(200);
  Press(100, 60, 0, 2), LetGo(200, 60, 0, 2);
  const auto edit = take.Write([this] { return ++last_id; });
  auto unused = song;
  edit(unused);
  song.tracks.pop_back();
  edit(song);
  EXPECT_EQ(Notes().size(), 1u);
  EXPECT_EQ(track().places.size(), 1u);
}

TEST_F(TakeTest, AKeyHeldPastTheRoundEndsWithItAsTheSongStops) {
  loop = Loop{0, kBar};
  Press(kBar - 100);
  take.End(50, 1, loop);
  ASSERT_TRUE(Write());
  EXPECT_EQ(Notes(), (std::vector<Note>{{kBar - 100, 100, 60, 90}}));
}

TEST_F(TakeTest, TheClipIsCalledAsItsTrack) {
  Press(100.6), LetGo(200);
  ASSERT_TRUE(Write());
  EXPECT_EQ(track().clips[0].name, "Track 1");
  EXPECT_EQ(Notes()[0].start, 101);
}

}  // namespace
}  // namespace studio
