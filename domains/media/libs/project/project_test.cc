#include "domains/media/libs/project/project.h"

#include <gtest/gtest.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace project {
namespace {

using Notes = std::vector<engine::Note>;
using To = engine::Signal::To;

// A project that uses everything the format has, bytes that aren't text among it.
Project Full(const juce::String& name = "Lead") {
  const char settings[] = "\0\xff\"\n settings";
  const Clip clip{.id = 9,
                  .name = "Verse",
                  .length = 1920,
                  .notes = std::vector<engine::Note>{{0, 480, 60, 100}, {480, 0, 127, 1}},
                  .controls = std::vector<Control>{
                      {0, 1, 127}, {5, Control::kBend, 16383}, {6, Control::kPressure, 0}}};
  return {{{name,
            Plugin{"VST3",
                   "Moono",
                   "MuchQ",
                   -5,
                   juce::MemoryBlock(settings, sizeof(settings)),
                   {{"a \"b\"\n", {{0, 1e-9f}}}, {"7", {{0, 0.0f}, {kLongest, 1.0f}}}}},
            7,
            {clip, {.id = 11, .name = "", .length = 960}},
            {{9, 3840, 7680, 480}, {9, kLongest - 1, 1, 0}},
            {-7.3, 0.25, true},
            {{4, {"VST3", "Toasty", "MuchQ", 6, {}}, false},
             {2, {"VST3", "Panini", "MuchQ", 8, {}, {{"8", {{1920, 0.5f}}}}}, true, 3}},
            false,
            12,
            {{13, -7.25}},
            {.volume = {{0, -60.0f}, {960, 0.1f}, {960, 1.0f / 3}}, .pan = {{5, -1.0f}}}},
           {juce::CharPointer_UTF8("Bläser \"2\"\n"), {}, 3},
           {.name = "Drums", .instrument = {}, .id = 12, .bus = true},
           {.name = "Echo", .instrument = {}, .id = 13, .bus = true, .out = 12}},
          {{0, 97.3}, {960, 1000.0 / 7}},
          {{0, 7, 8}, {3360, 4, 4}},
          engine::Loop{960, 4800},
          false,
          {{5, {"VST3", "Quokka", "MuchQ", 9, {}, {{"9", {{0, 0.75f}}}}}, true, 13}}};
}
// With a mover, which plays what the first track does.
Project Moved() {
  auto song = Full();
  song.tracks.push_back({.name = "Envelope",
                         .instrument = Plugin{"VST3", "Envelope", "MuchQ", 3, {}},
                         .id = 14,
                         .mover = true,
                         .follows = {7}});
  song.tracks[0].curves.signals = {{14, 1, To::kVolume, {}, -0.25f}, {14, 0, To::kPan, {}, 1.0f}};
  song.tracks[0].instrument->signals = {{14, 0, To::kParameter, "7", 0.5f}};
  auto& effect = song.tracks[0].effects[1].plugin;
  effect.curves["8"] = {{0, 0.5f}};
  effect.signals = {{14, 0, To::kParameter, "8", -1.0f}};
  song.effects[0].plugin.signals = {{14, 1, To::kParameter, "9", 0.125f}};
  return song;
}
// And what moves the whole mix, and a send.
Project Mixed() {
  auto song = Moved();
  song.mix = {.volume = -1.5, .pan = 0.125};
  song.curves = {.volume = {{0, 0.0f}, {1920, -60.0f}},
                 .pan = {{3, 0.5f}},
                 .signals = {{14, 1, To::kVolume, {}, 0.5f}}};
  song.tracks[0].sends[0].curve = {{0, -6.0f}, {960, 6.0f}};
  return song;
}
// A track with a loop that is cut at its start and goes round, and a hit that is whole.
Track Sampled(int id = 20) {
  return {.name = "Samples",
          .instrument = {},
          .id = id,
          .clips = {{.id = 1, .name = "Loop", .length = 960, .audio = Audio{"Loop.wav", 2.0}},
                    {.id = 2,
                     .name = "Hit",
                     .length = 960,
                     .audio = Audio{juce::CharPointer_UTF8("Bl\xc3\xa4ser.aif"), 0.25}}},
          .places = {{.clip = 1, .start = 960, .length = 9600, .from = 0.5, .repeats = true},
                     {.clip = 2, .start = 0, .length = 480, .cut = true}},
          .audio = true};
}

// And an audio track.
Project Arranged() {
  auto song = Mixed();
  song.tracks.push_back(Sampled());
  return song;
}
// As versions that had no curves knew it.
Project Still() {
  auto song = Full();
  for (auto& track : song.tracks) track.curves = {};
  ForEachPlugin(song, [](int, Plugin& plugin) { plugin.curves.clear(); });
  return song;
}
// And no buses.
Project Unrouted() {
  auto song = Still();
  Remove(song, 12);
  Remove(song, 13);
  song.tracks[0].effects[1].hears = 0;
  return song;
}
// And no effects.
Project Plain() {
  auto song = Unrouted();
  song.effects.clear();
  for (auto& track : song.tracks) track.effects.clear();
  return song;
}

juce::PluginDescription Installed(const char* name, int id, const char* file = "/a/A.vst3") {
  juce::PluginDescription plugin;
  plugin.pluginFormatName = "VST3";
  plugin.name = name;
  plugin.manufacturerName = "MuchQ";
  plugin.uniqueId = id;
  plugin.fileOrIdentifier = file;
  return plugin;
}

class ProjectTest : public ::testing::Test {
 protected:
  ~ProjectTest() override { folder.deleteRecursively(); }

  void Write(const juce::String& text) {
    EXPECT_TRUE(folder.createDirectory().wasOk());
    EXPECT_TRUE(saved.replaceWithText(text));
  }

  // One that isn't there yet.
  const juce::File folder =
      juce::File(std::getenv("TEST_TMPDIR")).getNonexistentChildFile("song", "");
  const juce::File saved = folder.getChildFile("project.json");
};

TEST_F(ProjectTest, OpensAsItWasSaved) {
  ASSERT_TRUE(Save(Arranged(), folder).wasOk());
  Project opened;
  const auto result = Open(folder, opened);  // Though its sound files aren't there.
  ASSERT_TRUE(result.wasOk()) << result.getErrorMessage();
  EXPECT_EQ(opened, Arranged());
}

TEST_F(ProjectTest, EachSendKeepsItsOwnCurve) {
  Project song;
  song.tracks = {{.name = "Lead", .instrument = {}, .id = 1},
                 {.name = "Hall", .instrument = {}, .id = 2, .bus = true},
                 {.name = "Echo", .instrument = {}, .id = 3, .bus = true}};
  song.tracks[0].sends = {{2, 0.0, {{0, -6.0f}}}, {3, 0.0, {{0, -12.0f}, {960, 0.0f}}}};
  ASSERT_TRUE(Save(song, folder).wasOk());
  Project opened;
  ASSERT_TRUE(Open(folder, opened).wasOk());
  EXPECT_EQ(opened, song);
}

TEST_F(ProjectTest, KnowsWhichAudioTracksItCouldNotOpenAgain) {
  const auto valid = [](auto change) {
    Project song{.tracks = {Sampled()}};
    change(song.tracks[0]);
    return Valid(song);
  };
  EXPECT_TRUE(valid([](auto&) {}));
  EXPECT_FALSE(valid([](auto& track) { track.audio = false; }));
  EXPECT_FALSE(valid([](auto& track) { track.bus = true; }));
  EXPECT_FALSE(valid([](auto& track) { track.mover = true; }));
  EXPECT_FALSE(valid([](auto& track) { track.instrument = Plugin{}; }));
  EXPECT_FALSE(valid([](auto& track) { track.clips[1].audio = {}; }));
  EXPECT_FALSE(valid([](auto& track) { track.clips[1].notes = Notes{{0, 1}}; }));
  for (const double seconds : {0.0, -1.0, std::nan(""), 86401.0})
    EXPECT_FALSE(valid([&](auto& track) { track.clips[1].audio->seconds = seconds; })) << seconds;
  for (const double from : {-0.1, 2.0, std::nan("")})
    EXPECT_FALSE(valid([&](auto& track) { track.places[0].from = from; })) << from;
  EXPECT_FALSE(valid([](auto& track) { track.places[0].offset = 1; }));
  // Or a song could read, or write over, what isn't its own.
  for (const char* const name :
       {"", "../project.json", "/etc/passwd", "a\\b", ".", "..", "a:b", "~", "~a"})
    EXPECT_FALSE(valid([&](auto& track) { track.clips[1].audio->file = name; })) << name;
  auto notes = Full();
  notes.tracks[0].places[0].repeats = true;
  EXPECT_FALSE(Valid(notes));
  notes.tracks[0].places[0].repeats = false;
  EXPECT_TRUE(Valid(notes));
  notes.tracks[0].places[0].cut = true;
  EXPECT_FALSE(Valid(notes));
}

TEST_F(ProjectTest, RefusesAudioThatItCannotRead) {
  ASSERT_TRUE(Save({.tracks = {Sampled()}}, folder).wasOk());
  const auto good = saved.loadFileAsString();
  for (const auto& [from, to] :
       std::vector<std::pair<const char*, const char*>>{{"\"audio\": true", "\"audio\": 1"},
                                                        {"\"file\"", "\"fill\""},
                                                        {"\"seconds\": 2.0", "\"seconds\": \"2\""},
                                                        {"\"from\"", "\"form\""},
                                                        {"\"repeats\": true", "\"repeats\": 1"},
                                                        {"\"cut\": true", "\"cut\": 1"}}) {
    ASSERT_TRUE(good.contains(from)) << from;
    Write(good.replaceFirstOccurrenceOf(from, to));
    Project opened;
    EXPECT_TRUE(Open(folder, opened).failed()) << to;
  }
}

const engine::TempoMap kAt120;

TEST(SoundsOfTest, EachPlaceIsOne) {
  const juce::File song("/song.mqstudio");
  const auto track = Sampled();
  EXPECT_EQ(SoundsOf(track, song),
            (std::vector<engine::Sound>{
                {SoundFile(song, "Loop.wav"), 960, 9600, 0.5, true},
                {SoundFile(song, track.clips[1].audio->file), 0, 480, 0.0, false}}));
  EXPECT_TRUE(NotesOf(track).empty());
  EXPECT_TRUE(SoundsOf(Full().tracks[0], song).empty());
}

TEST(AudioPlaceTest, IsAsLongAsItsFile) {
  const Audio audio{"a.wav", 1.5};
  EXPECT_EQ(LengthOf(audio, 960, kAt120), 3 * 960);
  EXPECT_EQ(LengthOf(audio, 960, engine::TempoMap({{0, 120}, {1920, 240}})), 960 + 4 * 960);
  // None of it is lost where it ends between two ticks.
  EXPECT_EQ(LengthOf({"a.wav", 0.50001}, 0, kAt120), 961);
  EXPECT_EQ(LengthOf({"a.wav", 1e-9}, 0, kAt120), 1);
}

TEST(AudioPlaceTest, CutAtItsStartTheRestStaysWhereItIs) {
  const auto track = Sampled();
  const Place hit{.clip = 2, .start = 960, .length = 480};
  const auto cut = From(track.clips[1], hit, 1200, kAt120);
  EXPECT_EQ(cut, (Place{.clip = 2, .start = 1200, .length = 240, .from = 0.125}));
  // And back, but no further than where the file begins.
  EXPECT_EQ(EarliestOf(track.clips[1], cut, kAt120), 960);
  EXPECT_EQ(From(track.clips[1], cut, 960, kAt120), hit);
}

TEST(AudioPlaceTest, OneThatRepeatsCanBeDrawnOutAtItsStart) {
  const auto track = Sampled();  // Of 3840 ticks, from a quarter of it in.
  const auto& loop = track.places[0];
  EXPECT_EQ(EarliestOf(track.clips[0], loop, kAt120), 0);
  const auto earlier = From(track.clips[0], loop, 0, kAt120);
  EXPECT_EQ(earlier, (Place{.clip = 1, .start = 0, .length = 10560, .from = 0.0, .repeats = true}));
  const auto wrapped =
      From(track.clips[0], {.clip = 1, .start = 1920, .length = 9600, .from = 0.5, .repeats = true},
           0, kAt120);
  EXPECT_DOUBLE_EQ(wrapped.from, 1.5);
  // Later than any second round, it is once again only a piece.
  const auto later = From(track.clips[0], loop, 9600, kAt120);
  EXPECT_FALSE(later.repeats);
  EXPECT_DOUBLE_EQ(later.from, 1.0);
}

TEST(AudioPlaceTest, DrawnPastItsEndItGoesRound) {
  const auto clip = Sampled().clips[1];
  const Place hit{.clip = 2, .start = 960, .length = 480};
  EXPECT_EQ(Until(clip, hit, 1100, kAt120),
            (Place{.clip = 2, .start = 960, .length = 140, .cut = true}));
  const auto longer = Until(clip, hit, 2400, kAt120);
  EXPECT_EQ(longer, (Place{.clip = 2, .start = 960, .length = 1440, .repeats = true}));
  EXPECT_EQ(Until(clip, longer, 1440, kAt120), hit);
}

// The parts of a clip of notes play what it did, wherever it is cut.
TEST(PlaceTest, NotesAreCutInTheSameWay) {
  const Clip riff{.id = 9, .name = "", .length = 960, .notes = Notes{{0, 240, 60}, {480, 480, 64}}};
  const Place whole{.clip = 9, .start = 960, .length = 2880, .offset = 480};
  const auto left = Until(riff, whole, 2400, kAt120), right = From(riff, whole, 2400, kAt120);
  EXPECT_EQ(left, (Place{.clip = 9, .start = 960, .length = 1440, .offset = 480}));
  EXPECT_EQ(right, (Place{.clip = 9, .start = 2400, .length = 1440, .offset = 0}));
  EXPECT_EQ(NotesOf({"", {}, 1, {riff}, {left, right}}), NotesOf({"", {}, 1, {riff}, {whole}}));
  EXPECT_EQ(EarliestOf(riff, whole, kAt120), 0);
  EXPECT_EQ(From(riff, whole, 0, kAt120),
            (Place{.clip = 9, .start = 0, .length = 3840, .offset = 480}));
}

// As the file keeps fewer digits than a double has.
TEST_F(ProjectTest, ALoopThatIsCutWhereItGoesRoundOpensAgain) {
  for (const auto& [bpm, samples] : {std::pair{90.0, 58800}, {63.0, 84000}, {120.0, 44100}})
    for (int round = 1; round < 9; ++round) {
      SCOPED_TRACE(::testing::Message() << bpm << ' ' << round);
      const engine::TempoMap tempo({{0, bpm}});
      auto track = Sampled();
      auto& clip = track.clips[0];
      clip.audio->seconds = samples / 44100.0;
      const Place loop{.clip = 1, .start = 0, .length = 20 * 1920, .repeats = true};
      track.places = {From(clip, loop, round * 1920, tempo)};
      EXPECT_EQ(track.places[0].from, 0.0);
      ASSERT_TRUE(Save({.tracks = {track}, .tempo = {{0, bpm}}}, folder).wasOk());
      Project opened;
      EXPECT_TRUE(Open(folder, opened).wasOk());
    }
}

TEST_F(ProjectTest, AClipStaysCutWhateverTheTempoWas) {
  Project song{.tracks = {Sampled()}};
  auto& track = song.tracks[0];
  track.places = {Until(track.clips[0], {.clip = 1, .start = 0, .length = 3840}, 1920, kAt120)};
  const auto cut = track.places;
  for (const double bpm : {60.0, 120.0}) {  // At the first it is just as long as its file.
    song.tempo = {{0, bpm}};
    KeepPace(song);
  }
  EXPECT_EQ(track.places, cut);
}

// Past the end of its file, which a slower tempo can bring nearer, there is nothing.
TEST_F(ProjectTest, CutInTheSilenceAfterItsFileItStaysSilent) {
  auto track = Sampled();
  const auto& clip = track.clips[0];  // Of 2 s.
  const auto cut = Until(clip, {.clip = 1, .start = 0, .length = 3840}, 3000, kAt120);
  const engine::TempoMap slow({{0, 60}});
  const auto first = Until(clip, cut, 2500, slow);
  EXPECT_EQ(first.length, 2500);
  EXPECT_FALSE(first.repeats);
  track.places = {first, From(clip, cut, 2500, slow)};
  ASSERT_TRUE(Save({.tracks = {track}, .tempo = {{0, 60}}}, folder).wasOk());
  Project opened;
  EXPECT_TRUE(Open(folder, opened).wasOk());
  EXPECT_TRUE(Until(clip, cut, 3840, slow).repeats);  // Drawn further, it does go round.
}

TEST(AudioPlaceTest, AnotherTempoCutsNothingOff) {
  Project song{.tracks = {Sampled()}};
  auto& places = song.tracks[0].places;
  places[1].cut = false;
  places.push_back({.clip = 2, .start = 960, .length = 200, .cut = true});
  const auto before = places;
  song.tempo = {{0, 240}};
  KeepPace(song);
  EXPECT_EQ(places[1].length, 960);  // To the end of its file.
  EXPECT_EQ(places[0], before[0]);   // As many beats as it was told to repeat for.
  EXPECT_EQ(places[2], before[2]);   // As it was cut.
  song.tempo = {{0, 77.7}};
  KeepPace(song);
  song.tempo = {};
  KeepPace(song);
  EXPECT_EQ(places, before);
}

// Of the sound files beside a song. What is in them doesn't matter here.
class KeepSoundTest : public ProjectTest {
 protected:
  juce::File Make(const juce::String& path, const juce::String& text) const {
    const auto file = folder.getChildFile("from").getChildFile("./" + path);
    EXPECT_TRUE(file.create().wasOk() && file.replaceWithText(text));
    return file;
  }
  juce::String Keep(const juce::File& file) const {
    juce::String name;
    const auto how = KeepSound(file, song, name);
    EXPECT_TRUE(how.wasOk()) << how.getErrorMessage();
    return name;
  }
  const juce::File song = folder.getChildFile("Song.mqstudio");
};

TEST_F(KeepSoundTest, TheSongHasACopy) {
  const auto kick = Make("Kick.wav", "kick");
  const auto name = Keep(kick);
  EXPECT_TRUE(name.matchesWildcard("Kick-????????.wav", false)) << name;
  ASSERT_TRUE(kick.deleteFile());
  EXPECT_EQ(SoundFile(song, name).loadFileAsString(), "kick");
}

TEST_F(KeepSoundTest, OneWithNoTypeGetsNone) {
  EXPECT_TRUE(Keep(Make("Kick", "kick")).matchesWildcard("Kick-????????", false));
}

TEST_F(KeepSoundTest, OneThatIsThereIsUsedAgain) {
  const auto kick = Keep(Make("Kick.wav", "kick")), other = Keep(Make("b/Kick.wav", "other"));
  EXPECT_NE(kick, other);
  EXPECT_EQ(Keep(Make("c/Kick.wav", "kick")), kick);
  EXPECT_EQ(Keep(SoundFile(song, other)), other);
  EXPECT_EQ(SoundFile(song, "x").getParentDirectory().getNumberOfChildFiles(juce::File::findFiles),
            2);
}

// As one that is missing would be taken for it, or that of another song would be written over.
TEST_F(KeepSoundTest, NoNameIsEverGivenAgain) {
  const auto kick = Make("Kick.wav", "kick");
  const auto first = Keep(kick);
  ASSERT_TRUE(SoundFile(song, first).deleteFile());
  EXPECT_NE(Keep(kick), first);
}

TEST_F(KeepSoundTest, EveryNameItGivesCanBeSaved) {
  const auto longest = juce::String::repeatedString("k", 200) + ".wav";
  for (const char* const name : {"a\\b.wav", "a:b.wav", "..wav", "\xc3\xa4 \"1\".wav", "~k.wav",
                                 "~root.wav", "Kick", ".wav", longest.toRawUTF8()}) {
    auto track = Sampled();
    track.clips[0].audio->file = Keep(Make(juce::CharPointer_UTF8(name), name));
    EXPECT_TRUE(Valid({.tracks = {track}})) << track.clips[0].audio->file;
  }
}

TEST_F(KeepSoundTest, SaysWhatItCannotCopyAndLeavesNothingOfIt) {
  juce::String name;
  EXPECT_TRUE(KeepSound(folder.getChildFile("None.wav"), song, name).failed());
  const auto kick = Make("Kick.wav", "more than ten letters");
  rlimit before;
  ASSERT_EQ(getrlimit(RLIMIT_FSIZE, &before), 0);
  const rlimit full{10, before.rlim_max};
  const auto handler = std::signal(SIGXFSZ, SIG_IGN);
  ASSERT_EQ(setrlimit(RLIMIT_FSIZE, &full), 0);
  const auto how = KeepSound(kick, song, name);
  setrlimit(RLIMIT_FSIZE, &before);
  std::signal(SIGXFSZ, handler);
  EXPECT_TRUE(how.failed());
  EXPECT_EQ(SoundFile(song, "x").getParentDirectory().getNumberOfChildFiles(juce::File::findFiles),
            0);
}

TEST_F(KeepSoundTest, ASongSavedElsewhereHasItsOwnToo) {
  const auto other = folder.getChildFile("Other.mqstudio");
  const auto kick = Keep(Make("Kick.wav", "kick")), snare = Keep(Make("Snare.wav", "snare"));
  ASSERT_TRUE(CopySounds({kick, "Missing.wav"}, song, other).wasOk());
  EXPECT_EQ(SoundFile(other, kick).loadFileAsString(), "kick");
  EXPECT_FALSE(SoundFile(other, snare).exists());
  EXPECT_TRUE(CopySounds({kick}, other, other).wasOk());
  EXPECT_EQ(SoundFile(other, kick).loadFileAsString(), "kick");
}

// Or the song would need the disk that it is on.
TEST_F(KeepSoundTest, ALinkIsCopiedAsWhatItIsTo) {
  const auto kick = Make("Kick.wav", "kick"), link = kick.getSiblingFile("Link.wav");
  ASSERT_TRUE(kick.createSymbolicLink(link, true));
  const auto kept = SoundFile(song, Keep(link));
  EXPECT_FALSE(kept.isSymbolicLink());
  EXPECT_EQ(kept.loadFileAsString(), "kick");
  ASSERT_TRUE(kick.deleteFile());
  ASSERT_TRUE(link.createSymbolicLink(kick, true));  // Each to the other.
  juce::String name;
  EXPECT_TRUE(KeepSound(link, song, name).failed());
}

TEST_F(KeepSoundTest, TheyGoOnceNoSongIsLeft) {
  const auto kick = Keep(Make("Kick.wav", "kick"));
  ASSERT_TRUE(Save({}, song).wasOk());  // Which doesn't need it, but a step of undo may.
  DropSounds(song);
  EXPECT_TRUE(SoundFile(song, kick).existsAsFile());
  ASSERT_TRUE(song.getChildFile("project.json").deleteFile());
  DropSounds(song);
  EXPECT_FALSE(SoundFile(song, kick).exists());
}

TEST_F(ProjectTest, AnEmptyOneOpensToo) {
  ASSERT_TRUE(Save({}, folder).wasOk());
  auto opened = Full();
  ASSERT_TRUE(Open(folder, opened).wasOk());
  EXPECT_EQ(opened, Project{});
}

TEST_F(ProjectTest, OpensWhatTheFirstVersionSaved) {
  Write(R"({"version": 1, "tracks": [{"name": "Lead"}, {"name": "Bass"}]})");
  Project opened;
  ASSERT_TRUE(Open(folder, opened).wasOk());
  EXPECT_EQ(opened, (Project{{{.name = "Lead", .instrument = {}, .id = 1},
                              {.name = "Bass", .instrument = {}, .id = 2}}}));
}

TEST_F(ProjectTest, OpensWhatTheSecondVersionSaved) {
  Project opened;
  const auto result = Open(juce::File::getCurrentWorkingDirectory()
                               .getChildFile(std::getenv("SECOND"))
                               .getParentDirectory(),
                           opened);
  ASSERT_TRUE(result.wasOk()) << result.getErrorMessage();
  auto saved = Plain();
  saved.tracks[0].mix = {};  // It had none.
  EXPECT_EQ(opened, saved);
}

TEST_F(ProjectTest, OpensWhatTheThirdVersionSaved) {
  Project opened;
  const auto result = Open(juce::File::getCurrentWorkingDirectory()
                               .getChildFile(std::getenv("THIRD"))
                               .getParentDirectory(),
                           opened);
  ASSERT_TRUE(result.wasOk()) << result.getErrorMessage();
  EXPECT_EQ(opened, Plain());
}

TEST_F(ProjectTest, OpensWhatTheFourthVersionSaved) {
  Project opened;
  const auto result = Open(juce::File::getCurrentWorkingDirectory()
                               .getChildFile(std::getenv("FOURTH"))
                               .getParentDirectory(),
                           opened);
  ASSERT_TRUE(result.wasOk()) << result.getErrorMessage();
  auto saved = Unrouted();
  saved.tracks[0].effects[1].plugin.settings = juce::MemoryBlock("eq", 2);
  saved.effects[0].plugin.settings = juce::MemoryBlock("limit", 5);
  EXPECT_EQ(opened, saved);
}

TEST_F(ProjectTest, OpensWhatTheFifthVersionSaved) {
  Project opened;
  const auto result = Open(juce::File::getCurrentWorkingDirectory()
                               .getChildFile(std::getenv("FIFTH"))
                               .getParentDirectory(),
                           opened);
  ASSERT_TRUE(result.wasOk()) << result.getErrorMessage();
  EXPECT_EQ(opened, Still());
}

TEST_F(ProjectTest, OpensWhatTheSixthVersionSaved) {
  Project opened;
  const auto result = Open(juce::File::getCurrentWorkingDirectory()
                               .getChildFile(std::getenv("SIXTH"))
                               .getParentDirectory(),
                           opened);
  ASSERT_TRUE(result.wasOk()) << result.getErrorMessage();
  EXPECT_EQ(opened, Full());
}

TEST_F(ProjectTest, OpensWhatTheSeventhVersionSaved) {
  Project opened;
  const auto result = Open(juce::File::getCurrentWorkingDirectory()
                               .getChildFile(std::getenv("SEVENTH"))
                               .getParentDirectory(),
                           opened);
  ASSERT_TRUE(result.wasOk()) << result.getErrorMessage();
  EXPECT_EQ(opened, Moved());
}

TEST_F(ProjectTest, OpensWhatTheEighthVersionSaved) {
  Project opened;
  const auto result = Open(juce::File::getCurrentWorkingDirectory()
                               .getChildFile(std::getenv("EIGHTH"))
                               .getParentDirectory(),
                           opened);
  ASSERT_TRUE(result.wasOk()) << result.getErrorMessage();
  EXPECT_EQ(opened, Mixed());
}

TEST_F(ProjectTest, OpensWhatTheNinthVersionSaved) {
  Project opened;
  const auto result = Open(juce::File::getCurrentWorkingDirectory()
                               .getChildFile(std::getenv("NINTH"))
                               .getParentDirectory(),
                           opened);
  ASSERT_TRUE(result.wasOk()) << result.getErrorMessage();
  EXPECT_EQ(opened, Arranged());
}

// A track or a send has one of each name too, and is before those of the mix.
TEST_F(ProjectTest, NeedsWhatTheMixHas) {
  Project song;
  song.tracks.resize(1);
  ASSERT_TRUE(Save(song, folder).wasOk());
  const auto text = saved.loadFileAsString();
  Project opened;
  for (const char* const name : {"\"mix\"", "\"curves\""}) {
    const int last = text.lastIndexOf(name);
    Write(text.substring(0, last) + "\"other\"" +
          text.substring(last + juce::String(name).length()));
    EXPECT_TRUE(Open(folder, opened).failed()) << name;
  }
  ASSERT_TRUE(Save(Mixed(), folder).wasOk());
  const auto mixed = saved.loadFileAsString();
  ASSERT_TRUE(mixed.contains("\"curve\""));
  Write(mixed.replace("\"curve\"", "\"other\""));
  EXPECT_TRUE(Open(folder, opened).failed());
}

TEST_F(ProjectTest, OpensWhatMovesOthers) {
  const auto song = Moved();
  ASSERT_TRUE(Save(song, folder).wasOk());
  Project opened;
  const auto result = Open(folder, opened);
  EXPECT_TRUE(result.wasOk()) << result.getErrorMessage();
  EXPECT_EQ(opened, song);
  const auto text = saved.loadFileAsString();
  for (const auto& [was, now] :
       std::vector<std::pair<const char*, const char*>>{{"\"mover\"", "\"other\""},
                                                        {"\"follows\"", "\"other\""},
                                                        {"\"signals\"", "\"other\""},
                                                        {"\"to\": \"pan\"", "\"to\": \"pen\""},
                                                        {"\"from\"", "\"other\""},
                                                        {"\"output\"", "\"other\""},
                                                        {"\"depth\"", "\"other\""}}) {
    ASSERT_TRUE(text.contains(was)) << was;
    Write(text.replace(was, now));
    EXPECT_TRUE(Open(folder, opened).failed()) << was;
  }
}

TEST(MoverTest, MustBeSoundToOpenAgain) {
  const auto valid = [](auto change) {
    auto song = Moved();
    change(song);
    return Valid(song);
  };
  EXPECT_TRUE(valid([](auto&) {}));
  EXPECT_FALSE(valid([](auto& song) { song.tracks.back().mover = false; }));
  EXPECT_FALSE(valid([](auto& song) {
    song.tracks.back().mover = false;
    song.tracks.back().follows = {};
  }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks.back().out = 13; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks.back().sends = {{13}}; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks.back().follows = {7, 7}; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks.back().follows = {14}; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks.back().follows = {99}; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[0].follows = {14}; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks.back().bus = true; }));
  EXPECT_FALSE(valid([](auto& song) {
    song.tracks.back().bus = true;
    song.tracks.back().instrument = {};
  }));
  // One that it follows, though it comes first.
  EXPECT_FALSE(valid([](auto& song) {
    std::ranges::rotate(song.tracks, song.tracks.end() - 1);
    song.tracks[1].places[0].clip = 99;
  }));
  const auto one = [&](auto change) {
    return valid([&](auto& song) { change(song.tracks[0].instrument->signals[0]); });
  };
  EXPECT_FALSE(one([](auto& signal) { signal.from = 99; }));
  EXPECT_FALSE(one([](auto& signal) { signal.from = 7; }));
  EXPECT_FALSE(one([](auto& signal) { signal.channel = -1; }));
  EXPECT_FALSE(one([](auto& signal) { signal.to = To::kVolume; }));
  EXPECT_FALSE(one([](auto& signal) { signal.parameter = "no curve"; }));
  EXPECT_FALSE(one([](auto& signal) { signal.depth = 1.1f; }));
  EXPECT_FALSE(one([](auto& signal) { signal.depth = 0.0f; }));
  EXPECT_FALSE(one([](auto& signal) { signal.depth = std::nanf(""); }));
  EXPECT_FALSE(valid([](auto& song) {
    auto& signals = song.tracks[0].curves.signals;
    signals.push_back(signals[0]);
  }));
  EXPECT_FALSE(valid([](auto& song) { song.effects[0].plugin.signals[0].from = 99; }));
  EXPECT_TRUE(valid([](auto& song) { song.curves.signals = {{14, 0, To::kPan, {}, 1.0f}}; }));
  EXPECT_FALSE(valid([](auto& song) { song.curves.signals = {{7, 0, To::kPan, {}, 1.0f}}; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[0].curves.signals[0].to = To::kParameter; }));
  // Nor can it move itself, by whatever way.
  EXPECT_FALSE(valid(
      [](auto& song) { song.tracks.back().curves.signals = {{14, 0, To::kVolume, {}, 1.0f}}; }));
  EXPECT_FALSE(valid([](auto& song) {
    song.tracks.push_back({.name = "Other", .instrument = {}, .id = 15, .mover = true});
    song.tracks.back().curves.signals = {{14, 0, To::kVolume, {}, 1.0f}};
    song.tracks[song.tracks.size() - 2].curves.signals = {{15, 0, To::kVolume, {}, 1.0f}};
  }));
  EXPECT_TRUE(valid([](auto& song) {
    song.tracks.push_back({.name = "Other", .instrument = {}, .id = 15, .mover = true});
    song.tracks.back().curves.signals = {{14, 0, To::kVolume, {}, 1.0f}};
  }));
}

TEST(MoverTest, NothingIsMovedByWhatHasGone) {
  auto song = Mixed();
  Remove(song, 14);
  EXPECT_TRUE(song.curves.signals.empty());
  EXPECT_TRUE(Valid(song));
  EXPECT_TRUE(song.tracks[0].curves.signals.empty());
  EXPECT_TRUE(song.effects[0].plugin.signals.empty());
  // A curve of one point was only where the knob is.
  EXPECT_FALSE(song.tracks[0].effects[1].plugin.curves.contains("8"));
  EXPECT_TRUE(song.tracks[0].instrument->curves.contains("7"));
  song = Moved();
  Remove(song, 7);
  EXPECT_TRUE(Valid(song));
  EXPECT_TRUE(song.tracks.back().follows.empty());
}

TEST(MoverTest, GoesNowhereAndMovesNothingOnceItIsHeard) {
  auto song = Moved();
  SetMover(song, 14, false);
  EXPECT_TRUE(Valid(song));
  EXPECT_FALSE(song.tracks.back().mover);
  EXPECT_TRUE(song.tracks[0].instrument->signals.empty());
  auto& track = song.tracks.back();
  track.out = 13;
  track.sends = {{12}};
  track.mix.mute = true;
  track.curves.signals = {{5, 0, To::kVolume, {}, 0.5f}};
  SetMover(song, 14, true);
  EXPECT_TRUE(Valid(song));
  EXPECT_TRUE(track.curves.signals.empty());  // It has no volume for them.
  EXPECT_TRUE(track.mover && track.out == 0 && track.sends.empty() && !track.mix.mute);
}

TEST(SetSignalTest, ReplacesTheOneThatGoesTheSameWay) {
  Plugin plugin;
  plugin.curves = {{"a", {{0, 0.5f}}}, {"b", {{0, 0.5f}}}, {"c", {{0, 0.5f}, {9, 0.5f}}}};
  const auto set = [&](const char* id, float depth, int channel = 0) {
    SetSignal(plugin, {1, channel, To::kParameter, id, depth});
  };
  set("a", 0.5f);
  set("a", 0.25f);
  set("a", 0.5f, 1);
  set("c", 0.5f);
  ASSERT_EQ(plugin.signals.size(), 3u);
  EXPECT_EQ(plugin.signals[0].depth, 0.25f);
  set("a", 0.0f);
  EXPECT_TRUE(plugin.curves.contains("a"));  // The other still moves it.
  set("a", 0.0f, 1);
  EXPECT_FALSE(plugin.curves.contains("a"));
  set("b", 0.0f);
  EXPECT_TRUE(plugin.curves.contains("b"));  // Nothing did.
  set("c", 0.0f);
  EXPECT_TRUE(plugin.curves.contains("c"));
  EXPECT_TRUE(plugin.signals.empty());
  // Someone drew this one.
  plugin.curves["d"] = {{9, 0.5f}};
  set("d", 0.5f);
  set("d", 0.0f);
  EXPECT_TRUE(plugin.curves.contains("d"));
  MixCurves mix{.volume = {{0, 0.0f}}, .pan = {}};
  SetSignal(mix, {1, 0, To::kVolume, {}, 1.0f});
  SetSignal(mix, {1, 0, To::kPan, {}, 1.0f});
  EXPECT_EQ(mix.signals.size(), 2u);
  SetSignal(mix, {1, 0, To::kVolume, {}, 0.0f});
  EXPECT_EQ(mix.signals.size(), 1u);
  EXPECT_EQ(mix.volume.size(), 1u);
}

TEST(ReachesTest, WhatItMoves) {
  const auto song = Moved();
  EXPECT_TRUE(Reaches(song, 14, 7));
  EXPECT_FALSE(Reaches(song, 14, 7, false));
  EXPECT_FALSE(Reaches(song, 7, 14));
}

TEST(IsHeardTest, AMoverIsNot) { EXPECT_FALSE(IsHeard(Moved(), 14)); }

TEST(NotesOfTest, AMoverHasThoseThatItFollows) {
  auto song = Moved();
  auto& mover = song.tracks.back();
  EXPECT_TRUE(std::ranges::is_permutation(NotesOf(song, mover), NotesOf(song.tracks[0])));
  mover.clips = {{.id = 20, .name = "", .length = 200, .notes = Notes{{0, 10, 60}}}};
  mover.places = {{20, 0, 200}};
  EXPECT_EQ(NotesOf(song, mover).size(), NotesOf(song.tracks[0]).size() + 1);
}

// A player has one note for each key. What opens it is the start of any, and what closes it the
// end of the last.
TEST(NotesOfTest, AMoverHoldsAKeyAsLongAsAnyThatItFollows) {
  const auto track = [](int id, Notes notes) {
    return Track{.name = "",
                 .instrument = {},
                 .id = id,
                 .clips = {{.id = 10 + id, .name = "", .length = 100, .notes = std::move(notes)}},
                 .places = {{10 + id, 0, 100}}};
  };
  const Project song{
      .tracks = {track(1, {{0, 90, 60}, {0, 5, 62}}),
                 track(2, {{20, 10, 60}, {95, 5, 60}}),
                 {.name = "", .instrument = {}, .id = 3, .mover = true, .follows = {1, 2}}}};
  EXPECT_EQ(NotesOf(song, song.tracks[2]),
            (Notes{{0, 20, 60}, {20, 70, 60}, {95, 5, 60}, {0, 5, 62}}));
  // But as its own instrument has them where they are on one track.
  const Project one{
      .tracks = {track(1, {{0, 90, 60}, {20, 10, 60}}),
                 {.name = "", .instrument = {}, .id = 3, .mover = true, .follows = {1}}}};
  EXPECT_EQ(NotesOf(one, one.tracks[1]), (Notes{{0, 20, 60}, {20, 10, 60}}));
}

TEST(RemoveTest, NothingGoesToWhatHasGoneOrHearsIt) {
  auto song = Full();
  Remove(song, 13);
  ASSERT_EQ(song.tracks.size(), 3u);
  EXPECT_TRUE(song.tracks[0].sends.empty());
  EXPECT_EQ(song.tracks[0].out, 12);
  EXPECT_EQ(song.effects[0].hears, 0);
  Remove(song, 12);
  EXPECT_EQ(song.tracks[0].out, 0);
  EXPECT_EQ(song.tracks[0].effects[1].hears, 3);
  Remove(song, 3);
  EXPECT_EQ(song.tracks[0].effects[1].hears, 0);
  EXPECT_TRUE(Valid(song));
}

TEST(ReachesTest, WhateverWayTheSoundTakes) {
  const auto song = Full();
  EXPECT_TRUE(Reaches(song, 7, 12));
  EXPECT_TRUE(Reaches(song, 7, 13));
  EXPECT_TRUE(Reaches(song, 3, 7));   // By a sidechain.
  EXPECT_TRUE(Reaches(song, 3, 12));  // And from there.
  EXPECT_TRUE(Reaches(song, 13, 12));
  EXPECT_TRUE(Reaches(song, 13, 13));
  EXPECT_FALSE(Reaches(song, 3, 7, false));
  EXPECT_FALSE(Reaches(song, 12, 13));
  EXPECT_FALSE(Reaches(song, 12, 7));
  EXPECT_FALSE(Reaches(song, 7, 3));
}

// One line for each, so that git can show what changed.
TEST_F(ProjectTest, ANoteIsALine) {
  ASSERT_TRUE(Save(Full(), folder).wasOk());
  EXPECT_TRUE(juce::StringArray::fromLines(saved.loadFileAsString())
                  .contains("            \"0 480 60 100\","))
      << saved.loadFileAsString();
}

// What it can't open again must never be saved.
TEST_F(ProjectTest, KnowsWhatItCouldNotOpenAgain) {
  EXPECT_TRUE(Valid({}));
  EXPECT_TRUE(Valid(Full()));
  const auto valid = [](auto change) {
    auto song = Full();
    change(song);
    return Valid(song);
  };
  EXPECT_FALSE(valid([](auto& song) { song.tracks[1].id = 7; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[1].id = 0; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[1].id = kHighestId + 1; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[0].effects[0].id = 0; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[0].effects[0].id = 3; }));  // A track's.
  EXPECT_FALSE(valid([](auto& song) { song.tracks[0].effects[0].id = 5; }));  // The mix's.
  EXPECT_FALSE(valid([](auto& song) { song.effects[0].id = kHighestId + 1; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[0].out = 3; }));  // It isn't a bus.
  EXPECT_FALSE(valid([](auto& song) { song.tracks[0].out = 99; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[0].out = 13; }));  // As it sends there too.
  EXPECT_FALSE(valid([](auto& song) { song.tracks[0].sends[0].to = 3; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[0].sends.push_back({13}); }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[0].sends[0].level = 6.1; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[0].sends[0].level = std::nan(""); }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[0].effects[0].hears = 99; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[0].effects[0].hears = 4; }));  // An effect.
  EXPECT_FALSE(valid([](auto& song) { song.effects[0].hears = 99; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[2].clips = song.tracks[0].clips; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[2].instrument = song.tracks[0].instrument; }));
  // What would hear itself.
  EXPECT_FALSE(valid([](auto& song) { song.tracks[2].out = 12; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[2].out = 13; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[2].sends = {{13}}; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[0].effects[0].hears = 7; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[0].effects[0].hears = 12; }));
  EXPECT_FALSE(valid([](auto& song) { song.tempo[0].bpm = std::nan(""); }));
  EXPECT_FALSE(valid([](auto& song) { song.tempo[0].bpm = 9; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[1].mix.volume = 6.1; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[1].mix.volume = -60.1; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[1].mix.volume = std::nan(""); }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[1].mix.pan = -1.1; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[1].mix.pan = 1.1; }));
  EXPECT_FALSE(valid([](auto& song) { song.tempo[1].at = -1; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[0].curves.volume = {{0, 6.1f}}; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[0].curves.volume = {{0, -60.1f}}; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[0].curves.volume = {{0, std::nanf("")}}; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[0].curves.pan = {{0, 1.1f}}; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[0].curves.pan = {{-1, 0.0f}}; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[0].curves.pan = {{kLongest + 1, 0.0f}}; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[0].curves.pan = {{9, 0.0f}, {8, 0.0f}}; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[0].instrument->curves["7"] = {}; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[0].instrument->curves["7"] = {{0, -0.1f}}; }));
  EXPECT_FALSE(
      valid([](auto& song) { song.tracks[0].effects[1].plugin.curves["8"] = {{0, 1.1f}}; }));
  EXPECT_FALSE(valid([](auto& song) { song.effects[0].plugin.curves["9"] = {}; }));
  EXPECT_TRUE(valid([](auto& song) { song.tracks[2].curves.volume = {{0, 0.5f}}; }));
  EXPECT_TRUE(valid([](auto& song) { song.tracks[0].sends[0].curve = {{0, 6.0f}}; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[0].sends[0].curve = {{0, 6.1f}}; }));
  EXPECT_TRUE(valid([](auto& song) { song.mix = {-60.0, -1.0}; }));
  EXPECT_FALSE(valid([](auto& song) { song.mix.volume = 6.1; }));
  EXPECT_FALSE(valid([](auto& song) { song.mix.mute = true; }));
  EXPECT_FALSE(valid([](auto& song) { song.curves.pan = {{0, 1.1f}}; }));
  EXPECT_FALSE(valid([](auto& song) { song.meters[0].unit = 3; }));
  EXPECT_FALSE(valid([](auto& song) { song.meters[0].unit = 0; }));
  EXPECT_FALSE(valid([](auto& song) { song.meters[0].beats = 65; }));
  EXPECT_FALSE(valid([](auto& song) { song.loop->end = song.loop->start; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[0].clips[0].length = kShortestClip - 1; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[0].clips[0].id = 0; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[0].clips[1].id = 9; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[0].places[0].clip = 3; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[0].places[0].length = 0; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[0].places[0].offset = -1; }));
  EXPECT_FALSE(valid([](auto& song) { song.tracks[0].places[1].length = 2; }));
  EXPECT_FALSE(valid(
      [](auto& song) { song.tracks[0].clips[0].notes = std::vector<engine::Note>{{0, 1, 128}}; }));
  EXPECT_FALSE(valid(
      [](auto& song) { song.tracks[0].clips[0].controls = std::vector<Control>{{0, 130, 0}}; }));
}

// What `place` plays of a clip that is 200 long.
Notes Of(Notes notes, Place place) {
  place.clip = 5;
  return NotesOf(
      {"", {}, 1, {{.id = 5, .name = "", .length = 200, .notes = std::move(notes)}}, {place}});
}

TEST(NotesOfTest, AClipPlaysWhereverItIs) {
  const Clip one{.id = 5, .name = "", .length = 200, .notes = Notes{{0, 10, 60}, {50, 10, 62}}};
  EXPECT_EQ(NotesOf({"", {}, 1, {one}, {{5, 100, 200}, {5, 5000, 200}}}),
            (Notes{{100, 10, 60}, {150, 10, 62}, {5000, 10, 60}, {5050, 10, 62}}));
  EXPECT_EQ(NotesOf({"", {}, 1, {one}, {}}), Notes{});
}

TEST(NotesOfTest, EndWithTheirPlace) {
  EXPECT_EQ(Of({{90, 500, 60}, {100, 10, 62}}, {.start = 1000, .length = 100}),
            (Notes{{1090, 10, 60}}));
}

TEST(NotesOfTest, RepeatUntilTheEndOfTheirPlace) {
  EXPECT_EQ(Of({{0, 10, 60}, {90, 500, 62}, {200, 10, 64}}, {.start = 100, .length = 500}),
            (Notes{{100, 10, 60},
                   {190, 110, 62},
                   {300, 10, 60},
                   {390, 110, 62},
                   {500, 10, 60},
                   {590, 10, 62}}));
}

// So a place can be trimmed from the left with the clip as it is.
TEST(NotesOfTest, CanBeginPartwayThroughTheClip) {
  EXPECT_EQ(Of({{0, 100, 60}, {90, 10, 62}}, {.start = 1000, .length = 300, .offset = 50}),
            (Notes{{1040, 10, 62}, {1150, 100, 60}, {1240, 10, 62}}));
}

TEST(NotesOfTest, OverlapAndHaveNoLengthIfTheySaySo) {
  const Clip one{.id = 5, .name = "", .length = 200, .notes = Notes{{0, 0, 60}}};
  EXPECT_EQ(NotesOf({"", {}, 1, {one}, {{5, 0, 200}, {5, 0, 200}}}),
            (Notes{{0, 0, 60}, {0, 0, 60}}));
}

// The engine has to be told of each one.
TEST(NotesOfTest, ASongCanOnlyPlaySoMany) {
  const auto song = [](engine::Tick turns) {
    return Project{{{"",
                     {},
                     1,
                     {{.id = 5, .name = "", .length = 120, .notes = Notes(100)}},
                     {{5, 0, 120 * turns}}}}};
  };
  EXPECT_TRUE(Valid(song(kMostNotes / 100)));
  EXPECT_FALSE(Valid(song(kMostNotes / 100 + 1)));
  auto two = song(kMostNotes / 100);
  two.tracks.push_back(two.tracks[0]);
  two.tracks[1].id = 2;
  EXPECT_FALSE(Valid(two));
  // A mover plays those that it follows again.
  auto followed = song(kMostNotes / 100);
  followed.tracks.push_back({.name = "", .instrument = {}, .id = 2, .mover = true});
  EXPECT_TRUE(Valid(followed));
  followed.tracks[1].follows = {1};
  EXPECT_FALSE(Valid(followed));
}

TEST(NotesOfTest, TrimmedNotesDoNotCount) {
  Notes chord(10'000, {500, 10, 60});
  chord.push_back({0, 10, 62});  // Out of order, as they may be.
  Track track{"", {}, 1, {{.id = 5, .name = "", .length = 960, .notes = chord}}, {}};
  for (int i = 0; i < 101; ++i) track.places.push_back({5, i * 240, 240});
  EXPECT_TRUE(Valid(Project{{track}}));
  EXPECT_EQ(NotesOf(track).size(), 101u);
}

TEST(NotesOfTest, CountsPartsOfAClipExactly) {
  Notes notes(100, {0, 10, 60});
  notes.push_back({60, 10, 62});
  const auto song = [&](engine::Tick length, int more) {
    Track track{"",
                {},
                1,
                {{.id = 5, .name = "", .length = 120, .notes = notes},
                 {.id = 6, .name = "", .length = 120, .notes = Notes(more)}},
                {}};
    track.places = {{5, 0, length, 60}, {6, 0, 120}};
    return Project{{track}};
  };
  // The note at 60, then 9,900 whole turns of 101.
  const engine::Tick length = 60 + 9'900 * 120;
  EXPECT_EQ(NotesOf(song(length, 0).tracks[0]).size(), 999'901u);
  EXPECT_TRUE(Valid(song(length, 99)));
  EXPECT_FALSE(Valid(song(length, 100)));
  EXPECT_FALSE(Valid(song(length + 1, 0)));
}

double Seconds(const std::function<void()>& what) {
  const auto start = std::chrono::steady_clock::now();
  what();
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

// Every edit checks the song. Looking through the clips for each place would take many times this.
TEST(NotesOfTest, ManyClipsInManyPlacesAreQuick) {
  Track track{"", {}, 1, {}, {}};
  for (int i = 1; i <= 50'000; ++i) {
    track.clips.push_back({.id = i, .name = "", .length = 960});
    track.places.push_back({50'000, i * 960, 960});
  }
  const Project song{{track}};
  EXPECT_LT(Seconds([&] {
              EXPECT_TRUE(Valid(song));
              EXPECT_EQ(NotesOf(song.tracks[0]), Notes{});
            }),
            2);
}

// They are kept, for when the clip is made longer again.
TEST(NotesOfTest, RepeatingNotesPastTheEndOfTheirClipIsQuick) {
  Track track{"", {}, 1, {{.id = 5, .name = "", .length = 120, .notes = Notes{{120, 10, 60}}}}, {}};
  for (int i = 0; i < 100; ++i) track.places.push_back({5, 0, kLongest});
  const Project song{{track}};
  EXPECT_LT(Seconds([&] {
              EXPECT_TRUE(Valid(song));
              EXPECT_EQ(NotesOf(song.tracks[0]), Notes{});
            }),
            2);
}

TEST(SharedTest, CopiesAreTheSameUntilOneIsReplaced) {
  const Shared<std::vector<int>> one(std::vector{1, 2});
  auto two = one;
  EXPECT_EQ(&*one, &*two);
  two = std::vector{1, 2};
  EXPECT_NE(&*one, &*two);
  EXPECT_EQ(one, two);
  two = std::vector{3};
  EXPECT_FALSE(one == two);
}

// Or a project in git would change each time it is saved.
TEST_F(ProjectTest, SavesTheSameTextForTheSameProject) {
  ASSERT_TRUE(Save(Full(), folder).wasOk());
  const auto first = saved.loadFileAsString();
  Project opened;
  ASSERT_TRUE(Open(folder, opened).wasOk());
  ASSERT_TRUE(Save(opened, folder).wasOk());
  EXPECT_EQ(saved.loadFileAsString(), first);
  EXPECT_TRUE(first.contains("Lead"));
}

TEST_F(ProjectTest, SaysNothingOfWhereAPluginIs) {
  const Project song{{{"Lead", Describe(Installed("Moono", 5, "/home/me/Moono.vst3"))}}};
  EXPECT_EQ(song.tracks[0].instrument->name, "Moono");
  EXPECT_EQ(song.tracks[0].instrument->manufacturer, "MuchQ");
  ASSERT_TRUE(Save(song, folder).wasOk());
  EXPECT_FALSE(saved.loadFileAsString().contains("/home"));
}

TEST_F(ProjectTest, FindsAPluginWhereverItIs) {
  juce::KnownPluginList installed;
  installed.addType(Installed("Other", 4, "/a/Other.vst3"));
  installed.addType(Installed("Moono 2", 5, "/b/Renamed.vst3"));
  const auto found = Find(Describe(Installed("Moono", 5)), installed);
  ASSERT_TRUE(found.has_value());
  EXPECT_EQ(found->fileOrIdentifier, "/b/Renamed.vst3");
}

// The Audio Unit's settings aren't the VST3's.
TEST_F(ProjectTest, FindsOnlyTheSameFormat) {
  auto unit = Installed("Moono", 5);
  unit.pluginFormatName = "AudioUnit";
  juce::KnownPluginList installed;
  installed.addType(unit);
  EXPECT_FALSE(Find(Describe(Installed("Moono", 5)), installed).has_value());
  EXPECT_TRUE(Find(Describe(unit), installed).has_value());
}

// JUCE's IDs are short hashes, so two plug-ins can have the same one.
TEST_F(ProjectTest, TellsApartTwoPluginsWithOneId) {
  auto stranger = Installed("Stranger", 5, "/a/Stranger.vst3");
  stranger.manufacturerName = "Someone";
  juce::KnownPluginList installed;
  installed.addType(stranger);
  EXPECT_FALSE(Find(Describe(Installed("Moono", 5)), installed).has_value());

  installed.addType(Installed("Squish", 5, "/a/Squish.vst3"));
  installed.addType(Installed("Moono", 5, "/a/Moono.vst3"));
  const auto found = Find(Describe(Installed("Moono", 5)), installed);
  ASSERT_TRUE(found.has_value());
  EXPECT_EQ(found->name, "Moono");
}

juce::PluginDescription By(const char* manufacturer, const char* name, const char* file) {
  auto plugin = Installed(name, 5, file);
  plugin.manufacturerName = manufacturer;
  return plugin;
}

TEST_F(ProjectTest, PrefersAnExactMatchToAPartialOneInAnyOrder) {
  const auto exact = By("MuchQ", "Moono", "/a/Moono.vst3");
  for (const auto& partial :
       {By("Someone", "Moono", "/b/Moono.vst3"), By("MuchQ", "Mono", "/b/Mono.vst3")}) {
    for (const auto& order : {std::pair{exact, partial}, std::pair{partial, exact}}) {
      juce::KnownPluginList installed;
      installed.addType(order.first);
      installed.addType(order.second);
      const auto found = Find(Describe(exact), installed);
      ASSERT_TRUE(found.has_value());
      EXPECT_EQ(found->fileOrIdentifier, exact.fileOrIdentifier);
    }
  }
}

// Its settings in the wrong plug-in would be worse than none.
TEST_F(ProjectTest, IsMissingIfTwoOthersCouldBeIt) {
  const auto moono = Describe(Installed("Moono", 5));
  juce::KnownPluginList installed;
  installed.addType(By("MuchQ", "Mono", "/a/Mono.vst3"));
  EXPECT_TRUE(Find(moono, installed).has_value());
  installed.addType(By("MuchQ", "Mono", "/b/Mono.vst3"));
  EXPECT_TRUE(Find(moono, installed).has_value()) << "one plug-in in two folders";
  installed.addType(By("Someone", "Moono", "/a/Moono.vst3"));
  EXPECT_FALSE(Find(moono, installed).has_value());
}

TEST_F(ProjectTest, WorkSetAsideStaysWhateverIsKeptLater) {
  ASSERT_TRUE(Autosave(Full(), folder).wasOk());
  const auto first = SetAsideAutosave(folder);
  EXPECT_FALSE(HasAutosave(folder));
  const auto kept = first.loadFileAsString();
  EXPECT_TRUE(kept.isNotEmpty());
  ASSERT_TRUE(Autosave({}, folder).wasOk());
  EXPECT_NE(SetAsideAutosave(folder), first);
  EXPECT_EQ(first.loadFileAsString(), kept);
}

TEST_F(ProjectTest, RefusesWhatItCannotReadAndChangesNothing) {
  ASSERT_TRUE(Save(Full(), folder).wasOk());
  const auto good = saved.loadFileAsString();
  const auto without = [&](const char* from, const char* to) {
    EXPECT_TRUE(good.contains(from)) << from;
    return good.replaceFirstOccurrenceOf(from, to);
  };
  for (const auto& text : {juce::String(),
                           juce::String("[]"),
                           juce::String("null"),
                           juce::String("{}"),
                           good.dropLastCharacters(good.length() / 2),
                           without("\"version\": 9", "\"version\": \"9\""),
                           without("\"tracks\"", "\"trucks\""),
                           without("\"Lead\"", "7"),
                           without("\"format\"", "\"farmat\""),
                           without("\"id\": \"", "\"id\": \"x"),
                           without("\"id\": \"fffffffb\"", "\"id\": \"\""),
                           without("\"id\": \"fffffffb\"", "\"id\": \"1fffffffb\""),
                           without("\"instrument\": {", "\"instrument\": 7, \"was\": {"),
                           without("\"settings\": \"", "\"settings\": \"*"),
                           without("\"id\": 7", "\"id\": \"7\""),
                           without("\"id\": 7", "\"id\": 3"),
                           without("\"id\": 7", "\"id\": 0"),
                           without("\"clips\"", "\"clops\""),
                           without("\"mix\"", "\"max\""),
                           without("\"effects\"", "\"defects\""),
                           without("\"on\": false", "\"on\": 0"),
                           without("\"hears\"", "\"heard\""),
                           without("\"hears\": 3", "\"hears\": 7"),
                           without("\"bus\"", "\"buzz\""),
                           without("\"bus\": true", "\"bus\": false"),
                           without("\"out\"", "\"in\""),
                           without("\"out\": 12", "\"out\": 3"),
                           without("\"sends\"", "\"spends\""),
                           without("\"to\": 13", "\"to\": 14"),
                           without("\"level\": -7.25", "\"level\": -72.5"),
                           without("\"plugin\"", "\"plugout\""),
                           without("\"id\": 4", "\"id\": 7"),
                           without("\"id\": 5", "\"id\": \"5\""),
                           without("\"mute\": true", "\"mute\": 1"),
                           without("\"pan\": 0.25", "\"pan\": 2.5"),
                           without("\"volume\"", "\"volumes\""),
                           without("\"tempo\"", "\"temper\""),
                           without("\"meters\"", "\"metres\""),
                           without("97.299999999999997", "1097.3"),
                           without("97.299999999999997", "\"97.3\""),
                           without("\"unit\": 8", "\"unit\": 7"),
                           without("\"beats\": 7", "\"beats\": 0"),
                           without("\"end\": 4800", "\"end\": 961"),
                           without("\"end\"", "\"and\""),
                           without("\"loops\": false", "\"loops\": 0"),
                           without("\"length\": 1920", "\"length\": 1"),
                           without("\"length\": 1920", "\"length\": 19200000000"),
                           without("\"id\": 9", "\"id\": 11"),
                           without("\"clip\": 9", "\"clip\": 7"),
                           without("\"places\"", "\"spaces\""),
                           without("\"offset\": 480", "\"offset\": 1920"),
                           without("\"start\": 3840", "\"start\": -1"),
                           without("\"start\": 3840", "\"start\": 1.5"),
                           without("0 480 60 100", "0 480 60"),
                           without("0 480 60 100", "0 480 60 100 1"),
                           without("0 480 60 100", "0 480 128 100"),
                           without("0 480 60 100", "0 480 60 0"),
                           without("0 480 60 100", "-1 480 60 100"),
                           without("0 480 60 100", "0 480 6O 100"),
                           without("0 480 60 100", "0 480 60 99999999999999999999"),
                           without("\"0 480 60 100\"", "480"),
                           without("5 bend 16383", "5 bend 16384"),
                           without("5 bend 16383", "5 band 1"),
                           without("5 bend 16383", "5 128 1"),
                           without("0 480 60 100", "0 480 60 18446744073709551716"),
                           without("0 1 127", "0 1 128"),
                           without("\"curves\"", "\"carves\""),
                           without("\"1920 0.5\"", "\"1920\""),
                           without("\"1920 0.5\"", "\"1920 0.5 1\""),
                           without("\"1920 0.5\"", "\"1920 half\""),
                           without("\"1920 0.5\"", "\"1920 0.5.5\""),
                           without("\"1920 0.5\"", "\"1920 0.5-3\""),
                           without("\"1920 0.5\"", "\"1920 0.5e\""),
                           without("\"1920 0.5\"", "\"1920 e\""),
                           without("\"1920 0.5\"", "\"1920 -\""),
                           without("\"1920 0.5\"", "\"1920 .\""),
                           without("\"1920 0.5\"", "\"1920 \""),
                           without("\"1920 0.5\"", "\"1920 5.0\""),
                           without("\"1920 0.5\"", "\"-1 0.5\"")}) {
    Write(text);
    if (text.isEmpty()) EXPECT_TRUE(saved.create().wasOk());
    auto opened = Full("Before");
    const auto result = Open(folder, opened);
    EXPECT_TRUE(result.failed()) << text;
    EXPECT_TRUE(result.getErrorMessage().contains("damaged")) << result.getErrorMessage();
    EXPECT_EQ(opened, Full("Before"));
  }
}

// Reading what it knows and saving that would lose the rest.
TEST_F(ProjectTest, RefusesOneFromANewerVersion) {
  Write(R"({"version": 10, "tracks": "whatever these become"})");
  Project opened;
  const auto result = Open(folder, opened);
  EXPECT_TRUE(result.getErrorMessage().contains("newer version")) << result.getErrorMessage();
}

TEST_F(ProjectTest, SaysWhenASongPlaysTooManyNotes) {
  ASSERT_TRUE(Save(Full(), folder).wasOk());
  Write(saved.loadFileAsString()
            .replace("\"start\": 3840", "\"start\": 0")
            .replace("\"length\": 7680", "\"length\": 1073741824"));
  auto opened = Full("Before");
  EXPECT_EQ(Open(folder, opened).getErrorMessage(), "Too many notes (limit 1000000)");
  EXPECT_EQ(opened, Full("Before"));
}

TEST_F(ProjectTest, SaysWhenThereIsNoProject) {
  Project opened;
  EXPECT_EQ(Open(folder, opened).getErrorMessage(), "No song found in " + folder.getFullPathName());
}

TEST_F(ProjectTest, AnAutosaveLeavesTheProjectAlone) {
  ASSERT_TRUE(Save(Full("Saved"), folder).wasOk());
  EXPECT_FALSE(HasAutosave(folder));
  ASSERT_TRUE(Autosave(Full("Later"), folder).wasOk());
  EXPECT_TRUE(HasAutosave(folder));
  Project opened;
  ASSERT_TRUE(Open(folder, opened).wasOk());
  EXPECT_EQ(opened, Full("Saved"));
  ASSERT_TRUE(OpenAutosave(folder, opened).wasOk());
  EXPECT_EQ(opened, Full("Later"));
}

TEST_F(ProjectTest, SavingLeavesNoAutosaveBehind) {
  ASSERT_TRUE(Autosave(Full("Earlier"), folder).wasOk());
  ASSERT_TRUE(Save(Full("Saved"), folder).wasOk());
  EXPECT_FALSE(HasAutosave(folder));
  EXPECT_EQ(folder.getNumberOfChildFiles(juce::File::findFiles), 1);
}

std::vector<juce::File> SettingsIn(const juce::File& folder) {
  std::vector<juce::File> files;
  for (const auto& file :
       folder.getChildFile("settings").findChildFiles(juce::File::findFiles, false))
    files.push_back(file);
  return files;
}

// A sampler's can be tens of megabytes, and an autosave follows every note drawn.
TEST_F(ProjectTest, WritesSettingsOnlyOnce) {
  auto song = Full();
  ASSERT_TRUE(Autosave(song, folder).wasOk());
  const auto files = SettingsIn(folder);
  ASSERT_EQ(files.size(), 1u);
  EXPECT_FALSE(
      folder.getChildFile("autosave.json")
          .loadFileAsString()
          .contains(juce::Base64::toBase64(song.tracks[0].instrument->settings->getData(),
                                           song.tracks[0].instrument->settings->getSize())));
  const juce::Time then(2001, 1, 1, 1, 1);
  ASSERT_TRUE(files[0].setLastModificationTime(then));
  song.tracks[0].name = "Later";
  ASSERT_TRUE(Autosave(song, folder).wasOk());
  ASSERT_TRUE(Save(song, folder).wasOk());
  Project opened;
  ASSERT_TRUE(Open(folder, opened).wasOk());
  ASSERT_TRUE(Autosave(opened, folder).wasOk());
  EXPECT_EQ(SettingsIn(folder), files);
  EXPECT_EQ(files[0].getLastModificationTime(), then);
}

TEST_F(ProjectTest, EffectsHaveTheirSettingsToo) {
  auto song = Full();
  const auto block = [](const char* text) { return juce::MemoryBlock(text, std::strlen(text)); };
  song.tracks[0].effects[1].plugin.settings = block("one");
  song.effects[0].plugin.settings = block("two");
  ASSERT_TRUE(Save(song, folder).wasOk());
  EXPECT_EQ(SettingsIn(folder).size(), 3u);
  Project opened;
  ASSERT_TRUE(Open(folder, opened).wasOk());
  EXPECT_EQ(*opened.effects[0].plugin.settings, block("two"));
  EXPECT_EQ(opened, song);
  // Or a project from somebody else could read any file here.
  const auto text = saved.loadFileAsString();
  Write(text.replace(song.effects[0].plugin.settings.name(), "../other"));
  EXPECT_TRUE(Open(folder, opened).getErrorMessage().contains("damaged"));
}

TEST(CurvesOfTest, HasTheSignalsToo) {
  const auto song = Moved();
  const auto& track = song.tracks[0];
  EXPECT_EQ(CurvesOf(track).signals, (std::vector{track.curves.signals[0], track.curves.signals[1],
                                                  track.instrument->signals[0]}));
  EXPECT_EQ(CurvesOf(song.effects[0].plugin),
            (engine::Curves{.parameters = song.effects[0].plugin.curves,
                            .signals = song.effects[0].plugin.signals}));
}

TEST(CurvesOfTest, HasThoseOfTheInstrument) {
  const auto song = Full();
  const auto& track = song.tracks[0];
  EXPECT_EQ(CurvesOf(track),
            (engine::Curves{track.curves.volume, track.curves.pan, track.instrument->curves}));
  EXPECT_EQ(CurvesOf(song.tracks[1]), engine::Curves());
}

TEST(PluginOfTest, FindsEachByItsId) {
  auto song = Full();
  EXPECT_EQ(PluginOf(song, 7)->name, "Moono");
  EXPECT_EQ(PluginOf(song, 2)->name, "Panini");
  EXPECT_EQ(PluginOf(song, 5)->name, "Quokka");
  EXPECT_EQ(PluginOf(song, 3), nullptr);  // That track has none.
  EXPECT_EQ(PluginOf(song, 1), nullptr);
  EXPECT_EQ(EffectsOf(song, 7), &song.tracks[0].effects);
  EXPECT_EQ(EffectsOf(song, engine::kMix), &song.effects);
  EXPECT_EQ(EffectsOf(song, 1), nullptr);
}

TEST(MixOfTest, FindsThatOfATrackOrOfThemAll) {
  auto song = Mixed();
  EXPECT_EQ(MixOf(song, 7), &song.tracks[0].mix);
  EXPECT_EQ(MixOf(song, engine::kMix), &song.mix);
  EXPECT_EQ(MixOf(song, 99), nullptr);
  EXPECT_EQ(MixCurvesOf(song, 7), &song.tracks[0].curves);
  EXPECT_EQ(MixCurvesOf(song, engine::kMix), &song.curves);
  EXPECT_EQ(MixCurvesOf(song, 99), nullptr);
  EXPECT_EQ(SendOf(song, 7, 13), &song.tracks[0].sends[0]);
  EXPECT_EQ(SendOf(song, 7, 12), nullptr);
  EXPECT_EQ(SendOf(song, engine::kMix, 13), nullptr);
}

TEST(GainOfTest, LeavesItToACurve) {
  EXPECT_NEAR(GainOf({1, -20.0}), 0.1f, 1e-6f);
  EXPECT_EQ(GainOf({1, -20.0, {{0, -40.0f}}}), 1.0f);
}

TEST_F(ProjectTest, KeepsOnlyTheSettingsThatSomethingNeeds) {
  auto song = Full();
  ASSERT_TRUE(Save(song, folder).wasOk());
  const auto turn = [&](const char* to) {
    song.tracks[0].instrument->settings = juce::MemoryBlock(to, std::strlen(to));
  };
  turn("two");
  ASSERT_TRUE(Autosave(song, folder).wasOk());
  EXPECT_EQ(SettingsIn(folder).size(), 2u);
  turn("three");
  ASSERT_TRUE(Autosave(song, folder).wasOk());
  EXPECT_EQ(SettingsIn(folder).size(), 2u);  // The saved one's and these.
  const auto aside = SetAsideAutosave(folder);
  turn("four");
  ASSERT_TRUE(Save(song, folder).wasOk());
  EXPECT_EQ(SettingsIn(folder).size(), 2u);  // These, and what was set aside.
  ASSERT_TRUE(aside.moveFileTo(folder.getChildFile("autosave.json")));
  Project opened;
  ASSERT_TRUE(OpenAutosave(folder, opened).wasOk());
  EXPECT_EQ(*opened.tracks[0].instrument->settings, juce::MemoryBlock("three", 5));
  DropAutosave(folder);
  EXPECT_EQ(SettingsIn(folder).size(), 1u);
  ASSERT_TRUE(Open(folder, opened).wasOk());
  EXPECT_EQ(opened, song);
}

TEST_F(ProjectTest, NeverDeletesAFileThatIsNotItsOwn) {
  const auto mine = folder.getChildFile("settings/mine.bin");
  ASSERT_TRUE(mine.create().wasOk());
  ASSERT_TRUE(Save(Full(), folder).wasOk());
  DropAutosave(folder);
  EXPECT_TRUE(mine.existsAsFile());
}

// One that can't be read may need any of them.
TEST_F(ProjectTest, DeletesNoSettingsBesideAProjectThatItCannotRead) {
  ASSERT_TRUE(Autosave(Full(), folder).wasOk());
  ASSERT_TRUE(folder.getChildFile("Kept.json").create().wasOk());
  DropAutosave(folder);
  EXPECT_EQ(SettingsIn(folder).size(), 1u);
}

#if JUCE_LINUX
TEST_F(ProjectTest, DeletesNoSettingsBesideAProjectThatItReadsOnlyPartOf) {
  ASSERT_TRUE(Autosave(Full(), folder).wasOk());
  // Which has another size than what there is to read.
  ASSERT_TRUE(juce::File("/proc/version").createSymbolicLink(folder.getChildFile("a.json"), true));
  DropAutosave(folder);
  EXPECT_EQ(SettingsIn(folder).size(), 1u);
}
#endif

TEST_F(ProjectTest, DeletesNoSettingsIfItCannotLookForProjects) {
  if (geteuid() == 0) GTEST_SKIP() << "root can always look";
  ASSERT_TRUE(Save(Full(), folder).wasOk());
  ASSERT_EQ(chmod(folder.getFullPathName().toRawUTF8(), 0300), 0);
  DropAutosave(folder);
  ASSERT_EQ(chmod(folder.getFullPathName().toRawUTF8(), 0700), 0);
  EXPECT_EQ(SettingsIn(folder).size(), 1u);
}

TEST_F(ProjectTest, CleansUpAfterACrashInTheMiddleOfAnAutosave) {
  ASSERT_TRUE(Save(Full(), folder).wasOk());
  const auto settings = folder.getChildFile("settings");
  const auto half = juce::Uuid().toString() + "_temp1f.bin";
  ASSERT_TRUE(folder.getChildFile("autosave_temp1f.json").create().wasOk());
  ASSERT_TRUE(settings.getChildFile(half).create().wasOk());
  const auto unused = settings.getChildFile(juce::Uuid().toString() + ".bin");
  ASSERT_TRUE(unused.create().wasOk());
  ASSERT_TRUE(Save(Full(), folder).wasOk());
  EXPECT_EQ(folder.getNumberOfChildFiles(juce::File::findFiles), 1);
  EXPECT_EQ(SettingsIn(folder).size(), 1u);
}

TEST_F(ProjectTest, SavingRepairsSettingsThatWereCutShort) {
  const auto song = Full();
  ASSERT_TRUE(Save(song, folder).wasOk());
  ASSERT_TRUE(SettingsIn(folder).at(0).replaceWithText("half"));
  ASSERT_TRUE(Save(song, folder).wasOk());
  Project opened;
  ASSERT_TRUE(Open(folder, opened).wasOk());
  EXPECT_EQ(opened, song);
}

TEST_F(ProjectTest, EndsWithItsLastClip) {
  EXPECT_EQ(EndOf({}), 0);
  Project song{{{.name = "A", .instrument = {}, .places = {{1, 5000, 1000}, {1, 0, 960}}},
                {.name = "B", .instrument = {}, .id = 2, .places = {{1, 5500, 400}}}}};
  EXPECT_EQ(EndOf(song), 6000);
}

TEST_F(ProjectTest, SaysWhichSettingsAreMissing) {
  ASSERT_TRUE(Save(Full(), folder).wasOk());
  const auto file = SettingsIn(folder).at(0);
  ASSERT_TRUE(file.deleteFile());
  auto opened = Full("Before");
  EXPECT_EQ(Open(folder, opened).getErrorMessage(), "Can't read " + file.getFullPathName());
  EXPECT_EQ(opened, Full("Before"));
}

// Or a project from somebody else could read any file here.
TEST_F(ProjectTest, ReadsSettingsFromNowhereElse) {
  ASSERT_TRUE(Save(Full(), folder).wasOk());
  const auto name = SettingsIn(folder).at(0).getFileNameWithoutExtension();
  ASSERT_TRUE(folder.getChildFile("other").replaceWithText("secret"));
  Write(saved.loadFileAsString().replace(name, "../other"));
  Project opened;
  EXPECT_TRUE(Open(folder, opened).getErrorMessage().contains("damaged"));
}

TEST_F(ProjectTest, ACopyElsewhereHasItsSettingsToo) {
  ASSERT_TRUE(Save(Full(), folder).wasOk());
  Project opened, copied;
  ASSERT_TRUE(Open(folder, opened).wasOk());
  const auto copy = folder.getChildFile("copy");
  ASSERT_TRUE(Save(opened, copy).wasOk());
  ASSERT_TRUE(Open(copy, copied).wasOk());
  EXPECT_EQ(copied, opened);
}

TEST_F(ProjectTest, AFullDiskLosesNothing) {
  ASSERT_TRUE(Save(Full("Saved"), folder).wasOk());
  auto later = Full("Later");
  ASSERT_TRUE(Autosave(later, folder).wasOk());
  later.tracks[0].name = "Lost";
  // Files can be made, but only this much written to them.
  rlimit before;
  ASSERT_EQ(getrlimit(RLIMIT_FSIZE, &before), 0);
  const rlimit full{10, before.rlim_max};
  const auto handler = std::signal(SIGXFSZ, SIG_IGN);
  ASSERT_EQ(setrlimit(RLIMIT_FSIZE, &full), 0);
  const auto save = Save(Full("Lost"), folder), autosave = Autosave(Full("Lost"), folder);
  // Whose settings are there already.
  EXPECT_TRUE(Autosave(later, folder).failed());
  setrlimit(RLIMIT_FSIZE, &before);
  std::signal(SIGXFSZ, handler);
  EXPECT_TRUE(save.failed());
  EXPECT_TRUE(autosave.failed());
  Project opened;
  ASSERT_TRUE(Open(folder, opened).wasOk());
  EXPECT_EQ(opened, Full("Saved"));
  ASSERT_TRUE(OpenAutosave(folder, opened).wasOk());
  EXPECT_EQ(opened, Full("Later"));
}

TEST_F(ProjectTest, DroppingAnAutosaveLeavesTheProjectAlone) {
  ASSERT_TRUE(Save(Full("Saved"), folder).wasOk());
  ASSERT_TRUE(Autosave(Full("Later"), folder).wasOk());
  DropAutosave(folder);
  EXPECT_FALSE(HasAutosave(folder));
  Project opened;
  ASSERT_TRUE(Open(folder, opened).wasOk());
  EXPECT_EQ(opened, Full("Saved"));
}

TEST_F(ProjectTest, SaysWhenItCannotReplaceTheLastOne) {
  ASSERT_TRUE(saved.getChildFile("a folder in the way").createDirectory().wasOk());
  EXPECT_TRUE(Save(Full(), folder).failed());
  Project opened;
  ASSERT_TRUE(OpenAutosave(folder, opened).wasOk());
  EXPECT_EQ(opened, Full());
}

TEST_F(ProjectTest, SaysWhenItCannotReplaceTheLastAutosave) {
  ASSERT_TRUE(folder.getChildFile("autosave.json/in the way").createDirectory().wasOk());
  EXPECT_TRUE(Autosave(Full(), folder).failed());
}

TEST_F(ProjectTest, SaysWhenItCannotSave) {
  const auto file = folder.getSiblingFile("file");
  ASSERT_TRUE(file.create().wasOk());
  const auto result = Save(Full(), file.getChildFile("song"));
  EXPECT_TRUE(result.failed());
  EXPECT_TRUE(result.getErrorMessage().isNotEmpty());
}

}  // namespace
}  // namespace project
