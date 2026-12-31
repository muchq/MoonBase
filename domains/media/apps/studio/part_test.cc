#include "domains/media/apps/studio/part.h"

#include <gtest/gtest.h>

#include <array>
#include <vector>

#include "domains/media/libs/engine/mix.h"
#include "domains/media/libs/engine/timeline.h"
#include "domains/media/libs/project/project.h"

namespace studio {
namespace {

constexpr engine::Tick kBeat = engine::kTicksPerBeat;

// A song needs no app, engine or plug-in to be placed.
class PartTest : public ::testing::Test {
 protected:
  // A note of a beat, `at` there.
  static project::Track Track(int id, const juce::String& plugin, engine::Tick at) {
    return {.name = "Track",
            .instrument = project::Plugin{"VST3", plugin, "Nobody", id,
                                          juce::MemoryBlock(plugin.toRawUTF8(), 4)},
            .id = id,
            .clips = {{.id = 1,
                       .name = "",
                       .length = kBeat,
                       .notes = std::vector<engine::Note>{{0, kBeat, 60, 100}}}},
            .places = {{1, at, kBeat}}};
  }
  // As if each were here, but for those with these names.
  static Found LookFor(const project::Track& track) {
    if (track.instrument->name == "Gone") return {};
    if (track.instrument->name == "Slow") return {.loading = true};
    juce::PluginDescription plugin;
    plugin.name = track.instrument->name;
    return {.plugin = plugin};
  }
  Order Place(Part part, engine::Loop selection = {}) const {
    return studio::Place(song, LookFor, 44100, part, file, selection);
  }

  const juce::File file = juce::File::getCurrentWorkingDirectory().getChildFile("Song.wav");
  project::Project song{.tracks = {Track(7, "Bass", 0), Track(4, "Lead", 4 * kBeat)},
                        .tempo = {{0, 90}, {kBeat, 140}},
                        .meters = {{0, 3, 4}},
                        .loop = engine::Loop{kBeat, 3 * kBeat}};
};

TEST_F(PartTest, HasAllThatTheSongIs) {
  const auto [job, silent, loading] = Place(Part::kSong);
  EXPECT_EQ(job.timeline, (engine::Timeline{.tempo = song.tempo, .meters = song.meters}));
  EXPECT_EQ(job.rate, 44100);
  EXPECT_EQ(job.from, 0);
  EXPECT_EQ(job.to, 5 * kBeat);
  EXPECT_TRUE(job.rings);
  ASSERT_EQ(job.outputs.size(), 1u);
  EXPECT_EQ(job.outputs[0].file, file);
  EXPECT_EQ(job.outputs[0].track, 0);
  ASSERT_EQ(job.tracks.size(), 2u);
  const auto& lead = job.tracks[1];
  EXPECT_EQ(lead.plugin.name, "Lead");
  EXPECT_EQ(lead.settings.toString(), "Lead");
  EXPECT_EQ(lead.notes, (std::vector<engine::Note>{{4 * kBeat, kBeat, 60, 100}}));
  EXPECT_TRUE(silent.empty() && loading.empty());
}

// So that a track's file has what it adds to the song, whatever the others do to it.
TEST_F(PartTest, TheSamePlaysForTheSongAsForEachTrack) {
  song.tracks.insert(song.tracks.begin() + 1, {Track(9, "Gone", 0), Track(2, "Quiet", 0)});
  song.tracks[2].places.clear();
  const auto all = Place(Part::kSong).job, each = Place(Part::kEachTrack).job;
  ASSERT_EQ(each.tracks.size(), 3u);
  for (size_t i = 0; i < 3; ++i) {
    EXPECT_EQ(each.tracks[i].plugin.name, all.tracks[i].plugin.name);
    EXPECT_EQ(each.tracks[i].notes, all.tracks[i].notes);
  }
  // One without notes too, as its instrument may play by itself.
  const std::array names{"1 Bass.wav", "3 Quiet.wav", "4 Lead.wav"};
  ASSERT_EQ(each.outputs.size(), names.size());
  for (size_t i = 0; i < names.size(); ++i) {
    EXPECT_EQ(each.outputs[i].file, file.getChildFile(names[i]));
    EXPECT_EQ(each.outputs[i].track, static_cast<int>(i) + 1);
  }
}

TEST_F(PartTest, MixesEachTrackAsTheSongDoesAndLeavesOutThoseThatAreMuted) {
  song.tracks[1].mix = {-3.5, 0.5};
  song.tracks.insert(song.tracks.begin(), {Track(9, "Muted", 0), Track(2, "Gone", 0)});
  song.tracks[0].mix.mute = song.tracks[1].mix.mute = true;
  song.tracks.push_back({.name = "Bare", .instrument = {}, .id = 8, .mix = {.mute = true}});
  for (const auto part : {Part::kSong, Part::kEachTrack}) {
    const auto [job, silent, loading] = Place(part);
    ASSERT_EQ(job.tracks.size(), 2u);
    EXPECT_EQ(job.tracks[0].mix, engine::Mix());
    EXPECT_EQ(job.tracks[1].mix, song.tracks[3].mix);
    EXPECT_TRUE(silent.empty());  // It wouldn't be heard anyway.
  }
  EXPECT_TRUE(Place(Part::kSong).job.gone.empty());
  const auto [job, silent, loading] = Place(Part::kEachTrack);
  // What they had when they weren't.
  EXPECT_EQ(job.gone,
            (std::vector{file.getChildFile("1 Muted.wav"), file.getChildFile("2 Gone.wav")}));
  const auto& files = job.outputs;
  ASSERT_EQ(files.size(), 2u);
  EXPECT_EQ(files[1].file, file.getChildFile("4 Lead.wav"));
  EXPECT_EQ(files[1].track, 2);
}

TEST_F(PartTest, OfTheLoopOrASelectionOnlyThat) {
  for (const auto& order : {Place(Part::kLoop), Place(Part::kSelection, {kBeat, 3 * kBeat})}) {
    EXPECT_EQ(order.job.from, kBeat);
    EXPECT_EQ(order.job.to, 3 * kBeat);
    EXPECT_FALSE(order.job.rings);
  }
}

// By ID, as two can have one name.
TEST_F(PartTest, SaysWhichTracksCantPlayIfTheyWouldBeHeard) {
  song.tracks[0].instrument->name = "Slow";
  song.tracks[1].instrument->name = "Gone";
  song.tracks.push_back(Track(9, "Bass", 0));
  song.tracks.push_back(Track(2, "Gone", 0));
  song.tracks.back().instrument = {};
  const auto all = Place(Part::kSong);
  EXPECT_EQ(all.loading, std::vector{7});
  EXPECT_EQ(all.silent, (std::vector{4, 2}));
  const auto loop = Place(Part::kLoop);
  EXPECT_TRUE(loop.loading.empty() && loop.silent.empty());
}

TEST_F(PartTest, IsTooLoudOnceItIsDistorted) {
  EXPECT_EQ(TooLoud(0.0f), "");
  EXPECT_EQ(TooLoud(1.0f), "");
  EXPECT_EQ(TooLoud(1.01f), "");
  EXPECT_EQ(TooLoud(1.02f), "0.2 dB too loud");
  EXPECT_EQ(TooLoud(2.0f), "6.0 dB too loud");
}

}  // namespace
}  // namespace studio
