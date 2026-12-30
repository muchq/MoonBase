#include "domains/media/libs/project/project.h"

#include <gtest/gtest.h>
#include <sys/resource.h>

#include <csignal>
#include <cstdlib>
#include <string>
#include <utility>

namespace project {
namespace {

// A project that uses everything the format has, bytes that aren't text among it.
Project Full(const juce::String& name = "Lead") {
  const char settings[] = "\0\xff\"\n settings";
  return {{{name, Plugin{"VST3", "Moono", "MuchQ", -5, {settings, sizeof(settings)}}},
           {juce::CharPointer_UTF8("Bläser \"2\"\n"), {}}}};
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
  ASSERT_TRUE(Save(Full(), folder).wasOk());
  Project opened;
  const auto result = Open(folder, opened);
  ASSERT_TRUE(result.wasOk()) << result.getErrorMessage();
  EXPECT_EQ(opened, Full());
}

TEST_F(ProjectTest, AnEmptyOneOpensToo) {
  ASSERT_TRUE(Save({}, folder).wasOk());
  auto opened = Full();
  ASSERT_TRUE(Open(folder, opened).wasOk());
  EXPECT_EQ(opened, Project{});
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
  EXPECT_EQ(Missing({{{"", moono}}}, installed).joinIntoString(" "), "Moono");
}

TEST_F(ProjectTest, NamesEachMissingPluginOnce) {
  juce::KnownPluginList installed;
  installed.addType(Installed("Here", 1));
  const auto track = [](const char* name, int id) {
    return Track{"", Describe(Installed(name, id))};
  };
  const Project song{
      {track("Gone", 2), track("Here", 1), Track{}, track("Gone", 2), track("Lost", 3)}};
  EXPECT_EQ(Missing(song, installed).joinIntoString(" "), "Gone Lost");
}

TEST_F(ProjectTest, RefusesWhatItCannotReadAndChangesNothing) {
  ASSERT_TRUE(Save(Full(), folder).wasOk());
  const auto good = saved.loadFileAsString();
  const auto without = [&](const char* from, const char* to) {
    EXPECT_TRUE(good.contains(from)) << from;
    return good.replaceFirstOccurrenceOf(from, to);
  };
  for (const auto& text :
       {juce::String(), juce::String("[]"), juce::String("null"), juce::String("{}"),
        good.dropLastCharacters(good.length() / 2), without("\"version\": 1", "\"version\": \"1\""),
        without("\"tracks\"", "\"trucks\""), without("\"Lead\"", "7"),
        without("\"format\"", "\"farmat\""), without("\"id\": \"", "\"id\": \"x"),
        without("\"id\": \"fffffffb\"", "\"id\": \"\""),
        without("\"id\": \"fffffffb\"", "\"id\": \"1fffffffb\""),
        without("\"instrument\": {", "\"instrument\": 7, \"was\": {"),
        without("\"settings\": \"", "\"settings\": \"*")}) {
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
  Write(R"({"version": 2, "tracks": "whatever these become"})");
  Project opened;
  const auto result = Open(folder, opened);
  EXPECT_TRUE(result.getErrorMessage().contains("newer version")) << result.getErrorMessage();
}

TEST_F(ProjectTest, SaysWhenThereIsNoProject) {
  Project opened;
  EXPECT_EQ(Open(folder, opened).getErrorMessage(),
            "There is no project in " + folder.getFullPathName());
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

TEST_F(ProjectTest, AFullDiskLosesNothing) {
  ASSERT_TRUE(Save(Full("Saved"), folder).wasOk());
  ASSERT_TRUE(Autosave(Full("Later"), folder).wasOk());
  // Files can be made, but only this much written to them.
  rlimit before;
  ASSERT_EQ(getrlimit(RLIMIT_FSIZE, &before), 0);
  const rlimit full{10, before.rlim_max};
  const auto handler = std::signal(SIGXFSZ, SIG_IGN);
  ASSERT_EQ(setrlimit(RLIMIT_FSIZE, &full), 0);
  const auto save = Save(Full("Lost"), folder), autosave = Autosave(Full("Lost"), folder);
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
