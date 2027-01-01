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

TEST(MessagesTest, AMixArrivesAsItIs) {
  for (const auto& mix : {Mix{}, Mix{-12.3, -0.25, false}, Mix{6.0, 1.0, true}})
    EXPECT_EQ(ReadMix(Write(mix)), mix);
}

TEST(MessagesTest, SoundsArriveAsTheyAre) {
  const std::vector<Sound> sounds{{juce::File("/a/\xc3\xa9 b.wav"), Tick{1} << 40, 960, 1.0 / 3, true},
                                  {juce::File("/c.aif"), 0, 1}};
  EXPECT_EQ(ReadSounds(Write(sounds)), sounds);
}

TEST(MessagesTest, CurvesArriveAsTheyAre) {
  const Curves all{.volume = {{0, -6.5f}, {Tick{1} << 30, 1.0f}},
                   .pan = {{960, -1.0f}},
                   .parameters = {{"12", {{0, 0.25f}, {0, 1.0f}}}, {"Two\nlines", {}}},
                   .signals = {{7, 3, Signal::To::kPan, {}, -0.5f},
                               {8, 0, Signal::To::kParameter, "Two\nlines", 0.25f}}};
  for (const auto& curves : {Curves{}, all}) EXPECT_EQ(ReadCurves(Write(curves)), curves);
}

TEST(MessagesTest, WhatAPluginOffersArrivesAsItIs) {
  for (const Offers& offers : {Offers{}, Offers{true,
                                                {{"1886548852", "Cutoff", 0.25f},
                                                 {"7",
                                                  "Gr\xc3\xb6\xc3\x9f"
                                                  "e"}},
                                                {"Left", "Envelope 2"},
                                                1}})
    EXPECT_EQ(ReadOffers(Write(offers)), offers);
}

TEST(MessagesTest, ChainsArriveAsTheyAre) {
  for (const auto& chains :
       {Chains{}, Chains{{kMix, {{}, true}}}, Chains{{1, {{{4}, {3, false}}}}, {2, {{{7}}, true}}},
        Chains{{1,
                {.links = {{4, true, -3}},
                 .out = {-3, 0.5f},
                 .sends = {{-4, 0.25f}, {-5, 1.0f, {{9, -6.0f}}}}}},
               {-3, {.bus = true, .out = {-4}}}},
        Chains{{1, {.signals = true, .follows = {2, -3}}}, {2, {}}}})
    EXPECT_EQ(ReadChains(Write(chains)), chains);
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
  job.tracks = {{plugin, settings, {{0, 960, 60, 1}, {960, 960, 61, 2}}, {-3.5, 0.5}},
                {plugin, {}, {}}};
  auto other = plugin;
  other.name = "Other";
  job.tracks[1].effects = {{plugin, settings}, {other, {}}};
  job.effects = {{other, settings, -1}};
  job.mix = {.volume = -2.0};
  job.curves.volume = {{0, 2.0f}};
  job.tracks[1].out = {-1, 0.5f};
  job.tracks[1].sends = {{-2, 0.25f}, {-1}};
  job.buses = {{{.volume = -3.0}, {{plugin, settings, 2}}, {-2}, {{kMix}}}, {}};
  job.tracks[1].curves.volume = {{0, 1.0f}};
  job.tracks[1].signals = true;
  job.tracks[1].effects[1].curves.parameters = {{"7", {{0, 0.5f}}}};
  job.buses[1].curves.pan = {{0, 0.5f}};
  job.buses[1].sounds = {{juce::File("/a/One.wav"), 960, 960, 0.5}};
  job.outputs = {{juce::File("/a/Song.wav")}, {juce::File("/a/Two.wav"), 2}};
  const auto read = ReadJob(Write(job));
  EXPECT_EQ(read.timeline, job.timeline);
  EXPECT_EQ(read.from, job.from);
  EXPECT_EQ(read.to, job.to);
  EXPECT_TRUE(read.rings);
  EXPECT_EQ(read.mix, job.mix);
  EXPECT_EQ(read.curves, job.curves);
  EXPECT_EQ(read.rate, job.rate);
  ASSERT_EQ(read.outputs.size(), 2u);
  EXPECT_EQ(read.tracks.at(1).curves, job.tracks[1].curves);
  EXPECT_FALSE(read.tracks[0].signals);
  EXPECT_TRUE(read.tracks[1].signals);
  EXPECT_EQ(read.tracks[1].effects.at(1).curves, job.tracks[1].effects[1].curves);
  EXPECT_EQ(read.buses.at(1).curves, job.buses[1].curves);
  EXPECT_EQ(read.buses[1].sounds, job.buses[1].sounds);
  for (size_t i = 0; i < 2; ++i) {
    EXPECT_EQ(read.outputs[i].file, job.outputs[i].file);
    EXPECT_EQ(read.outputs[i].track, job.outputs[i].track);
  }
  ASSERT_EQ(read.tracks.size(), 2u);
  const auto& track = read.tracks[0];
  EXPECT_EQ(track.plugin.name, plugin.name);
  EXPECT_EQ(track.plugin.fileOrIdentifier, plugin.fileOrIdentifier);
  EXPECT_EQ(track.settings, settings);
  EXPECT_EQ(track.notes, job.tracks[0].notes);
  EXPECT_EQ(track.mix, job.tracks[0].mix);
  EXPECT_TRUE(read.tracks[1].notes.empty());
  EXPECT_TRUE(track.effects.empty());
  ASSERT_EQ(read.tracks[1].effects.size(), 2u);
  EXPECT_EQ(read.tracks[1].effects[0].settings, settings);
  EXPECT_EQ(read.tracks[1].effects[1].plugin.name, "Other");
  EXPECT_EQ(read.tracks[1].out, job.tracks[1].out);
  EXPECT_EQ(read.tracks[1].sends, job.tracks[1].sends);
  ASSERT_EQ(read.buses.size(), 2u);
  EXPECT_EQ(read.buses[0].mix, job.buses[0].mix);
  ASSERT_EQ(read.buses[0].effects.size(), 1u);
  EXPECT_EQ(read.buses[0].effects[0].hears, 2);
  EXPECT_EQ(read.buses[0].out, job.buses[0].out);
  EXPECT_EQ(read.buses[0].sends, job.buses[0].sends);
  EXPECT_TRUE(read.buses[1].effects.empty());
  EXPECT_EQ(read.effects[0].hears, -1);
  ASSERT_EQ(read.effects.size(), 1u);
  EXPECT_EQ(read.effects[0].plugin.name, "Other");
  EXPECT_EQ(read.effects[0].settings, settings);
}

}  // namespace
}  // namespace engine
