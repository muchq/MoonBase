#include "domains/media/libs/engine/messages.h"

#include <gtest/gtest.h>

namespace engine {
namespace {

// A name is whatever its maker wrote.
const juce::StringArray kNames{"", "Two\nlines", "Keys"};

TEST(MessagesTest, AChoiceArrivesAsItWasMade) {
  for (const auto& off : {juce::StringArray(), juce::StringArray(""), kNames}) {
    const auto read = ReadChoice(Write(Choice{"Two\nlines", 256, off}));
    EXPECT_EQ(read.output, "Two\nlines");
    EXPECT_EQ(read.buffer, 256);
    EXPECT_EQ(read.off, off);
  }
}

TEST(MessagesTest, DevicesArriveAsTheyAre) {
  const Devices devices{kNames, "Keys",     44100.0,
                        512,    {256, 512}, {{"", true, 2, 1}, {"A", false, 1, 0}}};
  EXPECT_EQ(ReadDevices(Write(devices)), devices);
  EXPECT_EQ(ReadDevices(Write(Devices{})), Devices{});
}

TEST(MessagesTest, ASongArrivesAsItIs) {
  const std::vector<Note> notes{{0, 960, 60, 1}, {Tick{1} << 40, -1, 127, 127}};
  EXPECT_EQ(ReadNotes(Write(notes)), notes);
  EXPECT_EQ(ReadNotes(Write(std::vector<Note>())), std::vector<Note>());
  for (const auto& timeline : {Timeline{}, Timeline{.tempo = {{0, 97.3}, {960, 120}}},
                               Timeline{.tempo = {}, .loop = Loop{960, 1920}},
                               Timeline{.meters = {{0, 3, 4}, {960, 6, 8}}, .metronome = true}})
    EXPECT_EQ(ReadTimeline(Write(timeline)), timeline);
}

}  // namespace
}  // namespace engine
