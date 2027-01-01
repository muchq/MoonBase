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
  static Found LookFor(int, const project::Plugin& wanted) {
    if (wanted.name == "Gone") return {};
    if (wanted.name == "Slow") return {.loading = true};
    if (wanted.name == "Off") return {.off = true};
    juce::PluginDescription plugin;
    plugin.name = wanted.name;
    return {.plugin = plugin};
  }
  static project::Effect Effect(int id, const juce::String& plugin, bool on = true) {
    return {id, *Track(id, plugin, 0).instrument, on};
  }
  static std::vector<juce::String> Names(const std::vector<engine::Job::Effect>& effects) {
    std::vector<juce::String> names;
    for (const auto& effect : effects) names.push_back(effect.plugin.name);
    return names;
  }
  Order Place(Part part, engine::Loop selection = {}) const {
    return studio::Place(song, folder, LookFor, 44100, part, file, selection);
  }

  const juce::File folder{"/Song.mqstudio"};
  const juce::File file = juce::File::getCurrentWorkingDirectory().getChildFile("Song.wav");
  project::Project song{.tracks = {Track(7, "Bass", 0), Track(4, "Lead", 4 * kBeat)},
                        .tempo = {{0, 90}, {kBeat, 140}},
                        .meters = {{0, 3, 4}},
                        .loop = engine::Loop{kBeat, 3 * kBeat}};
};

TEST_F(PartTest, HasAllThatTheSongIs) {
  const auto [job, silent, loading, missing, stops] = Place(Part::kSong);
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

// With a sound that is a beat long, `at` there.
project::Track Sampled(int id, engine::Tick at) {
  return {.name = "Kick",
          .instrument = {},
          .id = id,
          .clips = {{.id = 1, .name = "", .length = kBeat, .audio = project::Audio{"Kick.wav", 1}}},
          .places = {{.clip = 1, .start = at, .length = kBeat, .from = 0.25, .repeats = true}},
          .mix = {.volume = -6.0},
          .audio = true};
}

TEST_F(PartTest, AudioTracksPlayToo) {
  song.tracks.push_back(Sampled(9, 2 * kBeat));
  song.tracks[2].effects = {Effect(11, "Echo")};
  song.tracks[2].curves.pan = {{0, 0.5f}};
  song.tracks.push_back({.name = "Drums", .instrument = {}, .id = 3, .bus = true});
  song.tracks[2].out = 3;
  const auto [job, silent, loading, missing, stops] = Place(Part::kSong);
  ASSERT_EQ(job.buses.size(), 2u);
  const auto& kick = job.buses[0];
  EXPECT_EQ(kick.sounds, (std::vector<engine::Sound>{{project::SoundFile(folder, "Kick.wav"),
                                                      2 * kBeat, kBeat, 0.25, true}}));
  EXPECT_EQ(kick.mix.volume, -6.0);
  EXPECT_EQ(Names(kick.effects), std::vector<juce::String>{"Echo"});
  EXPECT_EQ(kick.curves.pan, song.tracks[2].curves.pan);
  EXPECT_EQ(kick.out.to, -2);
  EXPECT_TRUE(silent.empty());
  // And each has a file, as has the bus that it goes to.
  const auto each = Place(Part::kEachTrack).job;
  ASSERT_EQ(each.outputs.size(), 4u);
  EXPECT_EQ(each.outputs[2].file, file.getChildFile("4 Drums/3 Kick.wav"));
  EXPECT_EQ(each.outputs[2].track, -1);
  EXPECT_EQ(each.outputs[3].file, file.getChildFile("4 Drums.wav"));
}

TEST_F(PartTest, ABounceHasATrackAsItIsBeforeItsMix) {
  song.tracks[0].mix = {.volume = -6.0, .pan = 0.5, .mute = true};
  song.tracks[0].curves.pan = {{0, 0.5f}};
  song.tracks[0].effects = {Effect(11, "Echo")};
  song.tracks[0].effects[0].hears = 3;  // A bus, so it needs what goes there.
  song.tracks.push_back({.name = "Drums", .instrument = {}, .id = 3, .bus = true});
  song.tracks.push_back(Sampled(9, 2 * kBeat));
  song.tracks[3].out = 3;
  song.tracks.push_back({.name = "Room", .instrument = {}, .id = 12, .bus = true});
  song.tracks[0].sends = {{.to = 12, .level = 0.0}};
  const auto [job, silent, loading, missing, stops] =
      PlaceBounce(song, folder, LookFor, 44100, 7, {}, file);
  ASSERT_EQ(job.tracks.size(), 1u);  // Not the other, which it has nothing of.
  const auto& bass = job.tracks[0];
  EXPECT_EQ(bass.mix, engine::Mix());
  EXPECT_TRUE(bass.curves.pan.empty());
  EXPECT_EQ(Names(bass.effects), std::vector<juce::String>{"Echo"});
  ASSERT_EQ(job.outputs.size(), 1u);
  EXPECT_EQ(job.outputs[0].file, file);
  EXPECT_EQ(job.outputs[0].track, 1);
  EXPECT_EQ(job.gone, std::vector<juce::File>());
  EXPECT_TRUE(std::ranges::any_of(job.buses, [](const auto& bus) { return !bus.sounds.empty(); }));
  EXPECT_EQ(job.from, 0);
  EXPECT_EQ(job.to, 5 * kBeat);  // As it can be heard after its own last clip.
  EXPECT_TRUE(job.rings);
}

// As it can duck what rings on.
TEST_F(PartTest, WhatIsPlayedWhileItRingsIsKept) {
  engine::Job job{.to = kBeat, .rings = true};
  const engine::Sound gone{.file = file, .at = 2 * kBeat, .length = kBeat};
  job.buses = {{.sounds = {gone}}};
  EXPECT_EQ(DropLost(job), juce::StringArray("Song.wav"));  // So it was looked for.
  job.rings = false;
  job.buses = {{.sounds = {gone}}};
  EXPECT_TRUE(DropLost(job).isEmpty());
}

TEST_F(PartTest, ABounceDoesNotNeedWhereItGoes) {
  song.tracks.push_back({.name = "Drums", .instrument = {}, .id = 3, .bus = true});
  song.tracks[2].effects = {Effect(11, "Off")};
  song.tracks[0].out = 3;
  const auto order = PlaceBounce(song, folder, LookFor, 44100, 7, {}, file);
  EXPECT_TRUE(order.silent.empty());
  EXPECT_EQ(order.job.outputs.size(), 1u);
}

TEST_F(PartTest, ABounceOfAClipHasThatOnly) {
  const auto first = song.tracks[1].places[0];
  auto again = first;
  again.start = 8 * kBeat;
  song.tracks[1].places.push_back(again);
  const auto job = PlaceBounce(song, folder, LookFor, 44100, 4, first, file).job;
  ASSERT_EQ(job.tracks.size(), 1u);
  EXPECT_EQ(job.tracks[0].notes, (std::vector<engine::Note>{{4 * kBeat, kBeat, 60, 100}}));
  EXPECT_EQ(job.from, 4 * kBeat);
  EXPECT_EQ(job.to, 5 * kBeat);
  const auto bass = PlaceBounce(song, folder, LookFor, 44100, 7, song.tracks[0].places[0], file);
  EXPECT_EQ(bass.job.to, kBeat);  // However long the song is.
}

TEST_F(PartTest, ASongOfOnlyAudioTracksIsASong) {
  song.tracks = {Sampled(9, 0)};
  EXPECT_EQ(Place(Part::kSong).job.outputs.size(), 1u);
  song.tracks[0].mix.mute = true;
  EXPECT_TRUE(Place(Part::kSong).job.outputs.empty());
  const auto each = Place(Part::kEachTrack).job;
  EXPECT_TRUE(each.outputs.empty() && each.buses.empty());
  EXPECT_EQ(each.gone, std::vector{file.getChildFile("1 Kick.wav")});
}

TEST_F(PartTest, AnEffectThatIsOffSilencesAnAudioTrackThatWouldBeHeard) {
  song.tracks = {Sampled(9, 2 * kBeat)};
  song.tracks[0].effects = {Effect(11, "Off")};
  const auto [job, silent, loading, missing, stops] = Place(Part::kSong);
  EXPECT_EQ(silent, std::vector{9});
  EXPECT_TRUE(job.outputs.empty());
  EXPECT_TRUE(Place(Part::kSelection, {0, 2 * kBeat}).silent.empty());
}

TEST_F(PartTest, MovesWhatTheSongDoes) {
  const engine::Curve a{{0, 0.25f}}, b{{0, 0.5f}}, c{{0, 0.75f}};
  song.tracks[0].out = 3;
  song.tracks[0].curves.volume = a;
  song.tracks[0].instrument->curves = {{"x", b}};
  song.tracks[0].effects = {Effect(11, "Echo")};
  song.tracks[0].effects[0].plugin.curves = {{"y", c}};
  song.effects = {Effect(12, "Limit")};
  song.effects[0].plugin.curves = {{"z", a}};
  song.tracks.push_back({.name = "Bus", .instrument = {}, .id = 3, .bus = true});
  song.tracks[2].curves.pan = b;
  song.mix.volume = -3.0;
  song.curves.volume = c;
  const auto job = Place(Part::kSong).job;
  EXPECT_EQ(job.tracks[0].curves, (engine::Curves{.volume = a, .parameters = {{"x", b}}}));
  EXPECT_EQ(job.tracks[1].curves, engine::Curves());
  EXPECT_EQ(job.tracks[0].effects[0].curves, (engine::Curves{.parameters = {{"y", c}}}));
  EXPECT_EQ(job.effects[0].curves, (engine::Curves{.parameters = {{"z", a}}}));
  EXPECT_EQ(job.buses[0].curves, (engine::Curves{.pan = b}));
  EXPECT_EQ(job.mix, song.mix);
  EXPECT_EQ(job.curves, (engine::Curves{.volume = c}));
  // It is for all of them together.
  const auto each = Place(Part::kEachTrack).job;
  EXPECT_EQ(each.mix, engine::Mix());
  EXPECT_EQ(each.curves, engine::Curves());
}

TEST_F(PartTest, HasWhatMovesIt) {
  using To = engine::Signal::To;
  project::SetMover(song, 7, true);
  song.tracks[0].follows = {4};
  project::SetSignal(song.tracks[1].curves, {7, 1, To::kPan, {}, 0.5f});
  song.tracks[1].instrument->curves["x"] = {{0, 0.5f}};
  project::SetSignal(*song.tracks[1].instrument, {7, 0, To::kParameter, "x", 0.5f});
  const auto order = Place(Part::kEachTrack);
  const auto& job = order.job;
  ASSERT_EQ(job.tracks.size(), 2u);
  EXPECT_TRUE(job.tracks[0].signals);
  EXPECT_FALSE(job.tracks[1].signals);
  EXPECT_EQ(job.tracks[0].notes.size(), 2u);
  EXPECT_EQ(
      job.tracks[1].curves.signals,
      (std::vector<engine::Signal>{{1, 1, To::kPan, {}, 0.5f}, {1, 0, To::kParameter, "x", 0.5f}}));
  // It has no file, and loses the one from when it was heard.
  ASSERT_EQ(job.outputs.size(), 1u);
  EXPECT_EQ(job.outputs[0].track, 2);
  EXPECT_EQ(job.gone, std::vector{file.getChildFile("1 Bass.wav")});
}

TEST_F(PartTest, HasOnlyWhatMovesWhatIsHeard) {
  using To = engine::Signal::To;
  song.tracks.push_back(Track(9, "Second", 0));
  project::SetMover(song, 7, true);
  project::SetMover(song, 9, true);
  const auto plugins = [&] {
    std::vector<juce::String> names;
    for (const auto& track : Place(Part::kSong).job.tracks) names.push_back(track.plugin.name);
    return names;
  };
  EXPECT_EQ(plugins(), std::vector<juce::String>{"Lead"});
  // One moves the other, which moves an effect.
  song.tracks[2].instrument->curves["x"] = {{0, 0.5f}};
  project::SetSignal(*song.tracks[2].instrument, {7, 0, To::kParameter, "x", 0.5f});
  EXPECT_EQ(plugins(), std::vector<juce::String>{"Lead"});
  song.tracks[1].effects = {Effect(11, "Echo", false)};
  auto& echo = song.tracks[1].effects[0];
  echo.plugin.curves["y"] = {{0, 0.5f}};
  project::SetSignal(echo.plugin, {9, 0, To::kParameter, "y", 0.5f});
  EXPECT_EQ(plugins(), std::vector<juce::String>{"Lead"});  // As that is bypassed.
  echo.on = true;
  EXPECT_EQ(plugins(), (std::vector<juce::String>{"Bass", "Lead", "Second"}));
  const auto job = Place(Part::kSong).job;
  EXPECT_EQ(job.tracks[2].curves.signals[0].from, 1);
  EXPECT_EQ(job.tracks[1].effects[0].curves.signals[0].from, 3);
  song.tracks[1].effects.clear();
  song.effects = {Effect(12, "Limit")};
  song.effects[0].plugin.curves["y"] = {{0, 0.5f}};
  project::SetSignal(song.effects[0].plugin, {7, 0, To::kParameter, "y", 0.5f});
  EXPECT_EQ(plugins(), (std::vector<juce::String>{"Bass", "Lead"}));
  EXPECT_EQ(Place(Part::kSong).job.effects[0].curves.signals[0].from, 1);
  song.effects.clear();
  project::SetSignal(song.curves, {7, 0, To::kVolume, {}, 0.5f});
  EXPECT_EQ(plugins(), (std::vector<juce::String>{"Bass", "Lead"}));
  EXPECT_EQ(Place(Part::kSong).job.curves.signals[0].from, 1);
  song.tracks[0].effects = {Effect(13, "Off")};  // What it plays comes before that.
  EXPECT_EQ(plugins(), (std::vector<juce::String>{"Bass", "Lead"}));
  EXPECT_TRUE(Place(Part::kSong).silent.empty());
  // Alone it makes no sound.
  song.tracks[1].instrument->name = "Gone";
  EXPECT_EQ(plugins(), std::vector<juce::String>{"Bass"});
  EXPECT_TRUE(Place(Part::kSong).job.outputs.empty());
  song.tracks[1].mix.mute = true;
  EXPECT_TRUE(Place(Part::kSong).job.outputs.empty());
  EXPECT_TRUE(AllMuted(song));
}

// What it moves would sound otherwise, even if the mover has no notes.
TEST_F(PartTest, SaysWhichMoversCannotPlay) {
  for (const juce::String name : {"Gone", "Slow"}) {
    song.tracks[0] = Track(7, name, 0);
    song.tracks[0].places.clear();
    project::SetMover(song, 7, true);
    song.tracks[1].curves.signals = {{7, 0, engine::Signal::To::kPan, {}, 0.5f}};
    const auto order = Place(Part::kSong);
    EXPECT_EQ(name == "Slow" ? order.loading : order.silent, std::vector{7});
    ASSERT_EQ(order.job.tracks.size(), 1u);
    EXPECT_TRUE(order.job.tracks[0].curves.signals.empty());
  }
}

// What it moves is the same with or without them.
TEST_F(PartTest, TheEffectsOfAMoverAreOnlyForWhatHearsIt) {
  project::SetMover(song, 7, true);
  song.tracks[1].curves.signals = {{7, 0, engine::Signal::To::kPan, {}, 0.5f}};
  for (const juce::String name : {"Gone", "Off", "Echo"}) {
    song.tracks[0].effects = {Effect(13, name)};
    song.tracks[1].effects.clear();
    const auto alone = Place(Part::kSong);
    EXPECT_TRUE(alone.missing.empty() && alone.silent.empty()) << name;
    EXPECT_TRUE(alone.job.tracks[0].effects.empty()) << name;
    song.tracks[1].effects = {Effect(14, "Squish")};
    song.tracks[1].effects[0].hears = 7;
    const auto order = Place(Part::kSong);
    const int hears = order.job.tracks[1].effects[0].hears;
    EXPECT_EQ(hears, name == "Off" ? -1 : 1);  // Silence, as it is in the window.
    EXPECT_EQ(order.silent, name == "Off" ? std::vector{7} : std::vector<int>());
    EXPECT_EQ(order.missing, name == "Gone" ? std::vector{13} : std::vector<int>());
    EXPECT_EQ(order.job.tracks[1].curves.signals.size(), 1u);
  }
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
    const auto [job, silent, loading, missing, stops] = Place(part);
    ASSERT_EQ(job.tracks.size(), 2u);
    EXPECT_EQ(job.tracks[0].mix, engine::Mix());
    EXPECT_EQ(job.tracks[1].mix, song.tracks[3].mix);
    EXPECT_TRUE(silent.empty());  // It wouldn't be heard anyway.
  }
  EXPECT_TRUE(Place(Part::kSong).job.gone.empty());
  const auto [job, silent, loading, missing, stops] = Place(Part::kEachTrack);
  // What they had when they weren't.
  EXPECT_EQ(job.gone,
            (std::vector{file.getChildFile("1 Muted.wav"), file.getChildFile("2 Gone.wav")}));
  const auto& files = job.outputs;
  ASSERT_EQ(files.size(), 2u);
  EXPECT_EQ(files[1].file, file.getChildFile("4 Lead.wav"));
  EXPECT_EQ(files[1].track, 2);
}

TEST_F(PartTest, GoesThroughTheEffectsThatAreOn) {
  song.tracks[1].effects = {Effect(11, "One"), Effect(12, "Bypassed", false), Effect(13, "Two")};
  song.effects = {Effect(14, "Three"), Effect(15, "Off", false)};
  for (const auto part : {Part::kSong, Part::kLoop, Part::kEachTrack}) {
    const auto order = Place(part);
    const auto& job = order.job;
    EXPECT_TRUE(job.tracks[0].effects.empty());
    EXPECT_EQ(Names(job.tracks[1].effects), (std::vector<juce::String>{"One", "Two"}));
    EXPECT_EQ(job.tracks[1].effects[1].settings.toString(), "Two");
    // Which acts on all of them at once, so no track's file could have it.
    EXPECT_EQ(Names(job.effects), part == Part::kEachTrack ? std::vector<juce::String>{}
                                                           : std::vector<juce::String>{"Three"});
    EXPECT_TRUE(order.missing.empty() && order.silent.empty() && !order.stops);
  }
}

TEST_F(PartTest, SaysWhichEffectsAreNotHere) {
  song.tracks[0].effects = {Effect(11, "Gone"), Effect(12, "One")};
  song.tracks[1].effects = {Effect(13, "Slow")};
  song.effects = {Effect(14, "Gone"), Effect(15, "Slow")};
  const auto order = Place(Part::kSong);
  EXPECT_EQ(order.missing, (std::vector{11, 14}));
  EXPECT_EQ(order.loading, (std::vector{13, 15}));
  EXPECT_EQ(Names(order.job.tracks[0].effects), std::vector<juce::String>{"One"});
  EXPECT_EQ(Place(Part::kEachTrack).missing, std::vector{11});
  // A track is in it without a note there, as some instruments sound without one.
  EXPECT_EQ(Place(Part::kLoop).missing, (std::vector{11, 14}));
  song.tracks[0].mix.mute = true;
  EXPECT_EQ(Place(Part::kSong).missing, std::vector{14});
}

// As in the app, where nothing comes out of it.
TEST_F(PartTest, AnEffectThatIsOffSilencesWhatItIsOn) {
  song.tracks[1].effects = {Effect(11, "Gone"), Effect(12, "Off")};
  const auto order = Place(Part::kSong);
  EXPECT_EQ(order.silent, std::vector{4});
  EXPECT_TRUE(order.missing.empty());
  EXPECT_EQ(order.job.tracks.size(), 1u);
  EXPECT_FALSE(order.stops);
  EXPECT_TRUE(Place(Part::kLoop).silent.empty());
  song.effects = {Effect(13, "Off")};
  EXPECT_EQ(Place(Part::kSong).stops, 13);
  EXPECT_TRUE(Place(Part::kSong).job.outputs.empty());
  EXPECT_FALSE(Place(Part::kEachTrack).stops);
  EXPECT_EQ(Place(Part::kEachTrack).job.outputs.size(), 1u);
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

// 1 Bass goes to 3 Drums, which goes to 4 All. 2 Lead sends to 5 Echo.
TEST_F(PartTest, BusesHaveFilesAndAFolderForWhatGoesThere) {
  song.tracks.push_back({.name = "Drums", .instrument = {}, .id = 20, .bus = true, .out = 21});
  song.tracks.push_back({.name = "All", .instrument = {}, .id = 21, .bus = true});
  song.tracks.push_back({.name = "Echo",
                         .instrument = {},
                         .id = 22,
                         .mix = {.volume = -3.0},
                         .effects = {Effect(30, "Hall")},
                         .bus = true});
  song.tracks[0].out = 20;
  song.tracks[1].sends = {{22, engine::Mix::kQuietest}, {21, -6.0, {{9, -3.0f}}}};
  const auto [job, silent, loading, missing, stops] = Place(Part::kEachTrack);
  ASSERT_EQ(job.buses.size(), 3u);
  EXPECT_EQ(job.tracks[0].out, (engine::Send{-1, 1.0f}));
  EXPECT_EQ(job.tracks[1].out, engine::Send());
  EXPECT_EQ(job.tracks[1].sends, (std::vector<engine::Send>{{-3, 0.0f}, {-2, 1.0f, {{9, -3.0f}}}}));
  EXPECT_EQ(job.buses[0].out, (engine::Send{-2, 1.0f}));
  EXPECT_EQ(job.buses[2].out, engine::Send());
  EXPECT_EQ(job.buses[2].mix, song.tracks[4].mix);
  EXPECT_EQ(Names(job.buses[2].effects), std::vector<juce::String>{"Hall"});
  std::vector<std::pair<juce::String, int>> files;
  for (const auto& output : job.outputs)
    files.emplace_back(output.file.getRelativePathFrom(file), output.track);
  EXPECT_EQ(files, (std::vector<std::pair<juce::String, int>>{{"4 All/3 Drums/1 Bass.wav", 1},
                                                              {"2 Lead.wav", 2},
                                                              {"4 All/3 Drums.wav", -1},
                                                              {"4 All.wav", -2},
                                                              {"5 Echo.wav", -3}}));
  EXPECT_TRUE(silent.empty() && missing.empty());
  song.tracks[2].mix.mute = true;
  // Outside the folders, those of an earlier export would be in the mix twice.
  EXPECT_EQ(Place(Part::kEachTrack).job.gone,
            (std::vector{file.getChildFile("1 Bass.wav"), file.getChildFile("4 All/3 Drums.wav"),
                         file.getChildFile("3 Drums.wav")}));
  EXPECT_EQ(Place(Part::kEachTrack).job.outputs.size(), 4u);
  EXPECT_TRUE(Place(Part::kSong).job.buses[0].mix.mute);
}

TEST_F(PartTest, AMutedTrackIsThereOnlyIfItIsListenedTo) {
  song.tracks[0].mix.mute = true;
  song.tracks[1].effects = {Effect(11, "Squish")};
  song.tracks[1].effects[0].hears = 7;
  for (const auto part : {Part::kSong, Part::kEachTrack}) {
    const auto order = Place(part);
    ASSERT_EQ(order.job.tracks.size(), 2u);
    EXPECT_TRUE(order.job.tracks[0].mix.mute);
    EXPECT_EQ(order.job.tracks[1].effects[0].hears, 1);
    EXPECT_EQ(order.job.outputs.size(), 1u);  // It has no file.
  }
  EXPECT_EQ(Place(Part::kEachTrack).job.gone, std::vector{file.getChildFile("1 Bass.wav")});
  song.tracks[1].effects[0].on = false;
  EXPECT_EQ(Place(Part::kSong).job.tracks.size(), 1u);
  song.tracks[1].effects.clear();
  song.effects = {Effect(12, "Squish")};
  song.effects[0].hears = 7;
  EXPECT_EQ(Place(Part::kSong).job.effects.at(0).hears, 1);
  EXPECT_EQ(Place(Part::kEachTrack).job.tracks.size(), 1u);  // Which have nothing of the mix.
  song.tracks[0].instrument->name = "Gone";
  EXPECT_EQ(Place(Part::kSong).silent, std::vector{7});
  // Silence, as when it plays. With 0 it would hear itself.
  EXPECT_LT(Place(Part::kSong).job.effects.at(0).hears, 0);
}

// One that ducks a track which nobody hears ducks nothing.
TEST_F(PartTest, WhatOnlyAMutedTrackListensToIsNotThere) {
  song.tracks[0].mix.mute = song.tracks[1].mix.mute = true;
  song.tracks[1].effects = {Effect(11, "Squish")};
  song.tracks[1].effects[0].hears = 7;
  song.tracks.push_back(Track(9, "Pad", 0));
  EXPECT_EQ(Place(Part::kSong).job.tracks.size(), 1u);
  song.tracks[2].effects = {Effect(12, "Squish")};
  song.tracks[2].effects[0].hears = 4;  // Now it is heard, by another.
  EXPECT_EQ(Place(Part::kSong).job.tracks.size(), 3u);
}

TEST_F(PartTest, NothingComesOutOfABusWithAnEffectThatIsOff) {
  song.tracks.push_back(
      {.name = "Drums", .instrument = {}, .id = 20, .effects = {Effect(30, "Off")}, .bus = true});
  EXPECT_TRUE(Place(Part::kSong).silent.empty());  // Nothing goes there.
  song.tracks[0].out = 20;
  const auto order = Place(Part::kSong);
  EXPECT_EQ(order.silent, std::vector{20});
  EXPECT_EQ(order.job.tracks[0].out.to, -1);  // And not past it to the mix.
  EXPECT_TRUE(order.job.buses[0].mix.mute);
  const auto each = Place(Part::kEachTrack).job.outputs;
  EXPECT_TRUE(std::ranges::none_of(each, [](const auto& output) { return output.track < 0; }));
}

TEST_F(PartTest, ABusThatNothingPlaysIntoGetsNoFile) {
  song.tracks.push_back({.name = "Drums", .instrument = {}, .id = 20, .bus = true});
  const auto bus = file.getChildFile("3 Drums.wav");
  EXPECT_EQ(Place(Part::kEachTrack).job.outputs.size(), 2u);
  EXPECT_EQ(Place(Part::kEachTrack).job.gone, std::vector{bus});
  song.tracks[0].out = 20;
  EXPECT_EQ(Place(Part::kEachTrack).job.outputs.size(), 3u);
  song.tracks[1].mix.mute = true;
  song.tracks[0].instrument->name = "Off";  // The old file is all that there is of it.
  const auto order = Place(Part::kEachTrack);
  EXPECT_TRUE(order.job.outputs.empty());
  EXPECT_EQ(order.silent, std::vector{7});
  EXPECT_EQ(std::ranges::count(order.job.gone, bus), 0);
  song.tracks[0].mix.mute = true;
  EXPECT_TRUE(Place(Part::kEachTrack).job.outputs.empty());
  song.tracks[0].instrument->name = "Any";  // It is there again, but only for a sidechain.
  song.tracks[1].mix.mute = false;
  song.tracks[1].effects = {Effect(11, "Squish")};
  song.tracks[1].effects[0].hears = 7;
  EXPECT_EQ(Place(Part::kEachTrack).job.tracks.size(), 2u);
  EXPECT_EQ(Place(Part::kEachTrack).job.outputs.size(), 1u);
}

TEST_F(PartTest, AMutedBusRunsNoEffectsUnlessItIsListenedTo) {
  song.tracks.push_back(
      {.name = "Echo", .instrument = {}, .id = 20, .mix = {.mute = true}, .bus = true});
  song.tracks[0].sends = {{20, 0.0}};
  for (const char* const name : {"Hall", "Gone", "Slow", "Off"}) {
    song.tracks[2].effects = {Effect(30, name)};
    const auto order = Place(Part::kSong);
    EXPECT_TRUE(order.job.buses.at(0).effects.empty()) << name;
    EXPECT_TRUE(order.missing.empty() && order.loading.empty() && order.silent.empty()) << name;
  }
  song.tracks[2].effects = {Effect(30, "Hall")};
  song.tracks[1].effects = {Effect(11, "Squish")};
  song.tracks[1].effects[0].hears = 20;
  EXPECT_EQ(Place(Part::kSong).job.buses.at(0).effects.size(), 1u);
}

TEST_F(PartTest, ThereIsNothingInTheMixIfEveryWayToItIsMuted) {
  song.tracks.push_back(
      {.name = "All", .instrument = {}, .id = 20, .mix = {.mute = true}, .bus = true});
  song.tracks[0].out = song.tracks[1].out = 20;
  EXPECT_TRUE(AllMuted(song));
  EXPECT_TRUE(Place(Part::kSong).job.outputs.empty());
  EXPECT_EQ(Place(Part::kEachTrack).job.outputs.size(), 2u);
  song.tracks.push_back({.name = "Echo", .instrument = {}, .id = 21, .bus = true});
  song.tracks[0].sends = {{21, 0.0}};
  EXPECT_FALSE(AllMuted(song));
}

TEST_F(PartTest, ABusIsNoTrackThatCouldBeHeard) {
  song.tracks.push_back({.name = "Drums", .instrument = {}, .id = 20, .bus = true});
  EXPECT_FALSE(AllMuted(song));
  song.tracks[0].mix.mute = song.tracks[1].mix.mute = true;
  EXPECT_TRUE(AllMuted(song));
}

TEST_F(PartTest, IsTooLoudOnceItIsDistorted) {
  EXPECT_EQ(TooLoud(0.0f), "");
  EXPECT_EQ(TooLoud(1.0f), "");
  EXPECT_EQ(TooLoud(1.01f), "");
  EXPECT_EQ(TooLoud(1.02f), "0.2 dB over full scale");
  EXPECT_EQ(TooLoud(2.0f), "6.0 dB over full scale");
}

}  // namespace
}  // namespace studio
