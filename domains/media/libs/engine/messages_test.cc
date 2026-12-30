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

}  // namespace
}  // namespace engine
