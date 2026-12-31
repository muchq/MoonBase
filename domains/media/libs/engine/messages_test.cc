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

TEST(MessagesTest, AJobArrivesAsItIs) {
  Job job{.timeline = {.tempo = {{0, 97.3}}, .meters = {{0, 3, 4}}},
          .from = 960,
          .to = Tick{1} << 40,
          .rings = true,
          .rate = 44100};
  juce::PluginDescription plugin;
  plugin.name = "Two\nlines";
  plugin.fileOrIdentifier = "/a/A.vst3";
  const juce::MemoryBlock settings("\0\xff", 2);
  job.outputs = {{juce::File("/a/One.wav"),
                  {{plugin, settings, {{0, 960, 60, 1}, {960, 960, 61, 2}}}, {plugin, {}, {}}}},
                 {juce::File("/a/Two.wav"), {}}};
  const auto read = ReadJob(Write(job));
  EXPECT_EQ(read.timeline, job.timeline);
  EXPECT_EQ(read.from, job.from);
  EXPECT_EQ(read.to, job.to);
  EXPECT_TRUE(read.rings);
  EXPECT_EQ(read.rate, job.rate);
  ASSERT_EQ(read.outputs.size(), 2u);
  EXPECT_EQ(read.outputs[1].file, job.outputs[1].file);
  EXPECT_TRUE(read.outputs[1].tracks.empty());
  ASSERT_EQ(read.outputs[0].tracks.size(), 2u);
  const auto& track = read.outputs[0].tracks[0];
  EXPECT_EQ(track.plugin.name, plugin.name);
  EXPECT_EQ(track.plugin.fileOrIdentifier, plugin.fileOrIdentifier);
  EXPECT_EQ(track.settings, settings);
  EXPECT_EQ(track.notes, job.outputs[0].tracks[0].notes);
  EXPECT_TRUE(read.outputs[0].tracks[1].notes.empty());
}

}  // namespace
}  // namespace engine
