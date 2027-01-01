#include "domains/media/apps/studio/library.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdlib>
#include <functional>
#include <thread>

namespace studio {
namespace {

juce::File Runfile(const char* variable) {
  return juce::File::getCurrentWorkingDirectory().getChildFile(std::getenv(variable));
}

class LibraryTest : public ::testing::Test {
 protected:
  LibraryTest() {
    home.deleteRecursively();
    setenv("HOME", home.getFullPathName().toRawUTF8(), 1);
    EXPECT_TRUE(Runfile("EXAMPLE").copyDirectoryTo(home.getChildFile(".vst3/Example.vst3")));
    EXPECT_TRUE(Runfile("FAULTY").copyDirectoryTo(disk.getChildFile("Faulty.vst3")));
  }
  ~LibraryTest() override { home.deleteRecursively(); }

  // The scanner, if this lets it run.
  juce::File Program(const juce::String& first) const {
    const auto program = home.getNonexistentChildFile("program", "");
    EXPECT_TRUE(program.replaceWithText("#!/bin/sh\n" + first + "\nexec " +
                                            Runfile("HELPER").getFullPathName().quoted() +
                                            " \"$@\"\n",
                                        false, false, "\n"));
    EXPECT_TRUE(program.setExecutePermission(true));
    return program;
  }
  [[nodiscard]] static bool Until(Library& of, const std::function<bool()>& so) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (!so() && std::chrono::steady_clock::now() < end) {
      of.Tick();
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return so();
  }
  // What there is, once it has stopped looking.
  static juce::String Found(Library& of) {
    EXPECT_TRUE(Until(of, [&] { return !of.looking(); }));
    juce::StringArray names;
    for (const auto& plugin : of.finds().plugins) names.add(plugin.name);
    for (const auto& [file, broke] : of.finds().skipped)
      names.add(juce::File(file).getFileName() + (broke ? " broke" : " is empty"));
    names.sort(false);
    return names.joinIntoString(", ");
  }
  juce::String Found() { return Found(library); }

  const juce::ScopedJuceInitialiser_GUI juce_;
  const juce::File home = juce::File(::testing::TempDir()).getChildFile("home");
  const juce::File disk = home.getChildFile("disk/plug-ins");
  const juce::File list = home.getChildFile("app/list.xml"), other = home.getChildFile("other.xml");
  Library library{Runfile("HELPER"), list, {other}};
};

TEST_F(LibraryTest, FindsThoseInTheSystemsFolders) {
  EXPECT_TRUE(SystemFolders().contains(home.getChildFile(".vst3").getFullPathName()));
  int changes = 0;
  library.on_change = [&] { ++changes; };
  library.Look();
  EXPECT_TRUE(library.looking());
  EXPECT_EQ(changes, 1);
  EXPECT_EQ(Found(), "Example");
  EXPECT_EQ(changes, 2);
}

TEST_F(LibraryTest, FindsThoseInAFolderUntilItIsRemoved) {
  library.Add(disk);
  EXPECT_EQ(Found(), "Example, Faulty");
  EXPECT_EQ(library.folders().joinIntoString(" "), disk.getFullPathName());
  library.Remove(disk.getFullPathName());
  EXPECT_TRUE(library.looking());
  EXPECT_EQ(Found(), "Example");
  EXPECT_TRUE(library.folders().isEmpty());
}

TEST_F(LibraryTest, AFolderIsAddedOnce) {
  library.Add(disk);
  library.Add(disk);
  library.Add(home.getChildFile(".vst3"));  // Which is the system's.
  EXPECT_EQ(library.folders().size(), 1);
  EXPECT_EQ(Found(), "Example, Faulty");
}

TEST_F(LibraryTest, FoldersThatAreGoneOrInsideEachOtherDoNoHarm) {
  for (const auto& each : {juce::File("/media/gone/plug-ins"), disk, home}) library.Add(each);
  EXPECT_EQ(Found(), "Example, Faulty");
}

// As when what it lacked is installed, which leaves its own file as it was.
TEST_F(LibraryTest, TriesASkippedOneAgainOnlyWhenAsked) {
  const auto lacks = home.getChildFile("lacks");
  ASSERT_TRUE(lacks.create().wasOk());
  Library breaks(
      Program("[ -e " + lacks.getFullPathName().quoted() + " ] && touch \"$4\" && exit 1"), list,
      {other});
  breaks.Look();
  EXPECT_EQ(Found(breaks), "Example.vst3 broke");
  ASSERT_TRUE(list.copyFileTo(other));
  ASSERT_TRUE(lacks.deleteFile());
  breaks.Look();
  EXPECT_EQ(Found(breaks), "Example.vst3 broke");
  breaks.TryAgain(breaks.finds().skipped[0].file);
  EXPECT_FALSE(other.loadFileAsString().contains("Example"));
  EXPECT_EQ(Found(breaks), "Example");
}

TEST_F(LibraryTest, TriesOneAgainThoughItIsLookingAtAnother) {
  const auto lacks = home.getChildFile("lacks");
  ASSERT_TRUE(lacks.create().wasOk());
  const auto lacking = "[ -e " + lacks.getFullPathName().quoted() + " ] && ";
  Library breaks(Program("case \"$*\" in *Faulty*) " + lacking + "sleep 60;; *) " + lacking +
                         "touch \"$4\" && exit 1;; esac"),
                 list);
  breaks.Look();
  EXPECT_EQ(Found(breaks), "Example.vst3 broke");
  breaks.Add(disk);
  ASSERT_TRUE(Until(breaks, [&] { return breaks.doing().endsWith("Faulty.vst3"); }));
  ASSERT_TRUE(lacks.deleteFile());
  breaks.TryAgain(breaks.finds().skipped.at(0).file);
  EXPECT_EQ(Found(breaks), "Example, Faulty");
}

TEST_F(LibraryTest, TriesAllAgain) {
  library.Look();
  EXPECT_EQ(Found(), "Example");
  // As if it had another name when it was found.
  EXPECT_TRUE(
      list.replaceWithText(list.loadFileAsString().replace("name=\"Example\"", "name=\"Old\"")));
  EXPECT_TRUE(other.replaceWithText("<KNOWNPLUGINS/>"));
  library.Look();
  EXPECT_EQ(Found(), "Old");
  library.TryAllAgain();
  EXPECT_FALSE(other.existsAsFile());
  EXPECT_EQ(Found(), "Example");
}

TEST_F(LibraryTest, SaysNothingOfWhatItSkippedInAFolderThatIsRemoved) {
  Library breaks(Program("case \"$*\" in *Faulty*) touch \"$4\"; exit 1;; esac"), list);
  breaks.SetFolders({disk.getFullPathName()});
  EXPECT_EQ(Found(breaks), "Example, Faulty.vst3 broke");
  breaks.Remove(disk.getFullPathName());
  EXPECT_EQ(Found(breaks), "Example");
}

TEST_F(LibraryTest, GoesWithoutWaitingForAPluginThatHangs) {
  double before = 0;
  {
    Library hangs(Program("sleep 60"), list);
    hangs.Look();
    EXPECT_TRUE(Until(hangs, [&] { return hangs.doing().endsWith("Example.vst3"); }));
    before = juce::Time::getMillisecondCounterHiRes();
  }
  EXPECT_LT(juce::Time::getMillisecondCounterHiRes() - before, 5000);
}

}  // namespace
}  // namespace studio
