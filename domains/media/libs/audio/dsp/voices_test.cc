#include "domains/media/libs/audio/dsp/voices.h"

#include <gtest/gtest.h>

#include <vector>

namespace audio {
namespace {

// Rings after its release until silenced.
struct Fake {
  void Start(int note, float velocity, float from, float place) {
    note_ = note;
    velocity_ = velocity;
    from_ = from;
    place_ = place;
    held_ = true;
    idle_ = false;
  }
  void Move(int note, bool slides) {
    note_ = note;
    place_ = 0.0f;
    slid_ = slides;
  }
  void Release() { held_ = false; }
  void Silence() {
    held_ = false;
    idle_ = true;
  }
  int note() const { return note_; }
  bool held() const { return held_; }
  bool idle() const { return idle_; }

  int note_ = 0;
  float velocity_ = 0.0f, from_ = 0.0f, place_ = 0.0f;
  bool held_ = false, idle_ = true, slid_ = false;
};

class VoicesTest : public ::testing::Test {
 protected:
  // Lowest first.
  std::vector<int> Notes() {
    std::vector<int> notes;
    voices.Each([&](const Fake& voice) { notes.push_back(voice.note()); });
    std::ranges::sort(notes);
    return notes;
  }
  void Strike(std::initializer_list<int> notes) {
    for (int note : notes) voices.NoteOn(note, 0.5f);
  }

  Voices<Fake, 3> voices;
};

TEST_F(VoicesTest, OneTooManyTakesOverTheOneHeldLongest) {
  Strike({60, 62, 64, 65});
  EXPECT_EQ(Notes(), (std::vector{62, 64, 65}));
}

TEST_F(VoicesTest, AReleasedOneGoesBeforeAHeldOneAndTheEarliestReleasedFirst) {
  Strike({60, 62, 64});
  voices.NoteOff(64);
  voices.NoteOff(62);
  Strike({70});
  EXPECT_EQ(Notes(), (std::vector{60, 62, 70}));
  Strike({72});
  EXPECT_EQ(Notes(), (std::vector{60, 70, 72}));
}

TEST_F(VoicesTest, AFreeOneGoesBeforeAReleasedOne) {
  Strike({60, 62});
  voices.NoteOff(60);
  Strike({64});
  EXPECT_EQ(Notes(), (std::vector{60, 62, 64}));
}

TEST_F(VoicesTest, StruckAgainANoteUsesItsOwn) {
  Strike({60, 62});
  voices.NoteOff(60);
  Strike({60});
  EXPECT_EQ(Notes(), (std::vector{60, 62}));
  EXPECT_TRUE(voices.newest().held());
}

TEST_F(VoicesTest, OneAtATimeStaysInTheMiddleWhateverRings) {
  Strike({60, 62});
  voices.NoteOff(60);
  voices.Solo(64, 0.5f, true);
  EXPECT_EQ(Notes(), (std::vector{60, 64}));
  EXPECT_EQ(voices.newest().from_, 62.0f);
  EXPECT_EQ(voices.newest().place_, 0.0f);
  voices.Move(65);
  EXPECT_EQ(Notes(), (std::vector{60, 65}));
  voices.Solo(67, 0.5f, false);
  EXPECT_EQ(voices.newest().from_, 67.0f);
}

TEST_F(VoicesTest, KeepingOneReleasesTheRestAndMakesItTheNewest) {
  Strike({60, 62, 64});
  voices.Keep(62);
  EXPECT_EQ(voices.newest().note(), 62);
  EXPECT_EQ(voices.newest().place_, 0.0f);
  int held = 0;
  voices.Each([&](const Fake& voice) { held += voice.held(); });
  EXPECT_EQ(held, 1);
}

TEST_F(VoicesTest, OfTwoWithTheSameNoteItKeepsOne) {
  Strike({60});
  voices.NoteOff(60);
  Strike({64});
  voices.Solo(60, 0.5f, true);
  Strike({60});  // On the one that rings.
  const auto held = [&] {
    int count = 0;
    voices.Each([&](const Fake& voice) { count += voice.held(); });
    return count;
  };
  ASSERT_EQ(held(), 2);
  voices.Keep(60);
  EXPECT_EQ(held(), 1);
  EXPECT_TRUE(voices.newest().held());
}

TEST_F(VoicesTest, ANoteComesFromTheLastOneStruckUntilSilence) {
  Strike({60});
  EXPECT_EQ(voices.newest().from_, 60.0f);
  voices.NoteOff(60);
  Strike({67});
  EXPECT_EQ(voices.newest().from_, 60.0f);
  EXPECT_EQ(voices.newest().velocity_, 0.5f);
  voices.Silence();
  EXPECT_EQ(voices.sounding(), 0u);
  Strike({72});
  EXPECT_EQ(voices.newest().from_, 72.0f);
}

TEST_F(VoicesTest, AMelodyStaysInTheMiddleAndAChordFansOut) {
  Strike({60});
  EXPECT_EQ(voices.newest().place_, 0.0f);
  voices.NoteOff(60);  // Still ringing.
  Strike({62});
  EXPECT_EQ(voices.newest().place_, 0.0f);
  Strike({64});
  EXPECT_LT(voices.newest().place_, 0.0f);
  Strike({65});
  EXPECT_GT(voices.newest().place_, 0.0f);
}

TEST_F(VoicesTest, ReleasingAllDoesNotPutTheRestAheadOfAnEarlierRelease) {
  Strike({60, 62, 64});
  voices.NoteOff(64);
  voices.ReleaseAll();
  EXPECT_EQ(voices.sounding(), 7u);
  Strike({70});
  EXPECT_EQ(Notes(), (std::vector{60, 62, 70}));
}

}  // namespace
}  // namespace audio
