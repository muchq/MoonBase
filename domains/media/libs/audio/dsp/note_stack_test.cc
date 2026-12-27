#include "domains/media/libs/audio/dsp/note_stack.h"

#include <gtest/gtest.h>

namespace audio {
namespace {

TEST(NoteStackTest, TheNewestIsOnTopAndReleasingItReturnsToTheOneBefore) {
  NoteStack notes;
  EXPECT_TRUE(notes.empty());
  notes.Press(57);
  notes.Press(60);
  notes.Press(69);
  EXPECT_EQ(notes.top(), 69);
  EXPECT_TRUE(notes.Release(60));
  EXPECT_EQ(notes.top(), 69);
  EXPECT_TRUE(notes.Release(69));
  EXPECT_EQ(notes.top(), 57);
  EXPECT_FALSE(notes.Release(69));
  EXPECT_EQ(notes.top(), 57);
  EXPECT_TRUE(notes.Release(57));
  EXPECT_TRUE(notes.empty());
}

TEST(NoteStackTest, PressingAHeldNoteMovesItToTheTop) {
  NoteStack notes;
  notes.Press(57);
  notes.Press(69);
  notes.Press(57);
  EXPECT_EQ(notes.top(), 57);
  notes.Release(57);
  EXPECT_EQ(notes.top(), 69);
  notes.Release(69);
  EXPECT_TRUE(notes.empty());
}

TEST(NoteStackTest, HoldsEveryKeyThereIsAndClears) {
  NoteStack notes;
  for (int round = 0; round < 2; ++round)
    for (int note = 0; note < 128; ++note) notes.Press(note);
  EXPECT_EQ(notes.top(), 127);
  notes.Clear();
  EXPECT_TRUE(notes.empty());
}

}  // namespace
}  // namespace audio
