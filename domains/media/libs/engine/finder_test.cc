#include "domains/media/libs/engine/finder.h"

#include <gtest/gtest.h>

#include <cstdlib>
#include <memory>

#include "domains/media/libs/engine/scanner.h"

namespace engine {
namespace {

juce::File Runfile(const char* variable) {
  return juce::File::getCurrentWorkingDirectory().getChildFile(std::getenv(variable));
}

// The real scanner, and how often it was asked.
class Counting final : public juce::KnownPluginList::CustomScanner {
 public:
  explicit Counting(int& opened) : opened_(opened) {}
  bool findPluginTypesFor(juce::AudioPluginFormat& format,
                          juce::OwnedArray<juce::PluginDescription>& found,
                          const juce::String& plugin) override {
    ++opened_;
    return scanner_.findPluginTypesFor(format, found, plugin);
  }

 private:
  int& opened_;
  Scanner scanner_{Runfile("HELPER")};
};

class FinderTest : public ::testing::Test {
 protected:
  FinderTest() { plugins_.createDirectory(); }
  ~FinderTest() override { folder_.deleteRecursively(); }

  juce::File InstallExample(const juce::String& name = "Example") {
    const auto bundle = plugins_.getChildFile(name + ".vst3");
    EXPECT_TRUE(Runfile("EXAMPLE").copyDirectoryTo(bundle));
    EXPECT_TRUE(bundle.getChildFile("Contents/x86_64-linux/Example.so").moveFileTo(Binary(bundle)));
    return bundle;
  }
  juce::File InstallCrashes(const juce::String& name = "Crashes") {
    const auto bundle = plugins_.getChildFile(name + ".vst3");
    EXPECT_TRUE(Binary(bundle).getParentDirectory().createDirectory().wasOk());
    EXPECT_TRUE(Runfile("CRASHES").copyFileTo(Binary(bundle)));
    return bundle;
  }
  static juce::File Binary(const juce::File& bundle) {
    return bundle.getChildFile("Contents/x86_64-linux")
        .getChildFile(bundle.getFileNameWithoutExtension() + ".so");
  }
  // Without touching the bundle's folder, as copying a new one over it doesn't.
  static void Update(const juce::File& bundle, const juce::File& binary) {
    const auto before = bundle.getLastModificationTime();
    EXPECT_TRUE(binary.copyFileTo(Binary(bundle)));
    EXPECT_TRUE(Binary(bundle).setLastModificationTime(before + juce::RelativeTime::hours(1)));
    EXPECT_EQ(bundle.getLastModificationTime(), before);
  }

  // What an app does each time it opens. Returns the plug-ins it opened.
  int Find(const juce::String& within = "") {
    return Find(juce::FileSearchPath(plugins_.getChildFile(within).getFullPathName()));
  }
  int Find(const juce::FileSearchPath& folders) {
    int opened = 0;
    list = std::make_unique<juce::KnownPluginList>();
    list->setCustomScanner(std::make_unique<Counting>(opened));
    empty = FindPlugins(*list, format, folders, remembered, go_on);
    list->setCustomScanner(nullptr);
    return opened;
  }

  const juce::ScopedJuceInitialiser_GUI juce_;
  juce::VST3PluginFormatHeadless format;
  std::unique_ptr<juce::KnownPluginList> list;
  juce::StringArray empty;
  GoOn go_on = [](const auto&) { return true; };

 private:
  const juce::File folder_ =
      juce::File(std::getenv("TEST_TMPDIR")).getNonexistentChildFile("f", "");

 protected:
  const juce::File plugins_ = folder_.getChildFile("plugins");
  // In a folder that isn't there yet, as the first time an app runs.
  const juce::File remembered = folder_.getChildFile("app/plugins.xml");
};

TEST_F(FinderTest, OpensNothingWhenNothingIsNew) {
  InstallExample();
  EXPECT_EQ(Find(), 1);
  ASSERT_EQ(list->getNumTypes(), 1);
  EXPECT_EQ(Find(), 0);
  ASSERT_EQ(list->getNumTypes(), 1);
  EXPECT_EQ(list->getTypes()[0].name, "Example");
}

TEST_F(FinderTest, OpensOnlyTheNewOne) {
  InstallExample();
  Find();
  InstallExample("Another");
  EXPECT_EQ(Find(), 1);
  EXPECT_EQ(list->getNumTypes(), 2);
}

TEST_F(FinderTest, FindsOnesInAFolderOfTheirOwn) {
  InstallExample("MuchQ/Example");
  EXPECT_EQ(Find(), 1);
  EXPECT_EQ(list->getNumTypes(), 1);
}

TEST_F(FinderTest, OpensOneUpdatedInPlace) {
  const auto example = InstallExample();
  Find();
  Update(example, Runfile("EXAMPLE").getChildFile("Contents/x86_64-linux/Example.so"));
  EXPECT_EQ(Find(), 1);
  EXPECT_EQ(Find(), 0);
  EXPECT_EQ(list->getNumTypes(), 1);
}

TEST_F(FinderTest, DropsOneThatAnUpdateBroke) {
  const auto example = InstallExample();
  Find();
  Update(example, Runfile("CRASHES"));
  EXPECT_EQ(Find(), 1);
  EXPECT_EQ(list->getNumTypes(), 0);
  EXPECT_EQ(Find(), 0);
}

// Or a song could open with a different one each time.
TEST_F(FinderTest, KeepsTwoCopiesInTheSameOrder) {
  InstallExample("One");
  InstallExample("Two");
  Find();
  ASSERT_EQ(list->getNumTypes(), 2);
  const auto first = list->getTypes()[0].fileOrIdentifier;
  Find();
  EXPECT_EQ(list->getTypes()[0].fileOrIdentifier, first);
}

TEST_F(FinderTest, ForgetsAFolderItIsNoLongerGiven) {
  InstallExample("Old/Example");
  InstallExample("New/Example");
  Find("Old");
  EXPECT_EQ(Find("New"), 1);
  ASSERT_EQ(list->getNumTypes(), 1);
  EXPECT_TRUE(list->getTypes()[0].fileOrIdentifier.contains("/New/"));
}

TEST_F(FinderTest, OpensOneThatChanged) {
  const auto example = InstallExample();
  Find();
  EXPECT_TRUE(
      example.setLastModificationTime(juce::Time::getCurrentTime() - juce::RelativeTime::hours(1)));
  EXPECT_EQ(Find(), 1);
  EXPECT_EQ(list->getNumTypes(), 1);
}

TEST_F(FinderTest, ForgetsOneThatIsGone) {
  const auto example = InstallExample();
  EXPECT_EQ(Find(), 1);
  EXPECT_TRUE(example.deleteRecursively());
  EXPECT_EQ(Find(), 0);
  EXPECT_EQ(list->getNumTypes(), 0);
}

TEST_F(FinderTest, DoesNotOpenOneThatCrashedAgain) {
  const auto crashes = InstallCrashes();
  EXPECT_EQ(Find(), 1);
  EXPECT_EQ(Find(), 0);
  EXPECT_EQ(list->getBlacklistedFiles().joinIntoString(" "), crashes.getFullPathName());
}

TEST_F(FinderTest, TriesACrashedOneAgainOnceItIsUpdated) {
  const auto plugin = InstallCrashes("Example");
  Find();
  Update(plugin, Runfile("EXAMPLE").getChildFile("Contents/x86_64-linux/Example.so"));
  EXPECT_EQ(Find(), 1);
  EXPECT_EQ(list->getNumTypes(), 1);
  EXPECT_TRUE(list->getBlacklistedFiles().isEmpty());
}

TEST_F(FinderTest, ForgetsEveryCrashedOneThatIsGone) {
  const auto one = InstallCrashes("One"), two = InstallCrashes("Two");
  EXPECT_EQ(Find(), 2);
  EXPECT_TRUE(one.deleteRecursively());
  EXPECT_TRUE(two.deleteRecursively());
  Find();
  EXPECT_TRUE(list->getBlacklistedFiles().isEmpty());
}

TEST_F(FinderTest, TriesAReinstalledOneAgain) {
  const auto crashes = InstallCrashes();
  Find();
  EXPECT_TRUE(crashes.deleteRecursively());
  Find();
  InstallCrashes();
  EXPECT_EQ(Find(), 1);
}

TEST_F(FinderTest, StartsAgainFromADamagedFile) {
  InstallExample();
  Find();
  EXPECT_TRUE(remembered.replaceWithText("<KNOWNPLUGINS><PLU"));
  EXPECT_EQ(Find(), 1);
  EXPECT_EQ(list->getNumTypes(), 1);
}

TEST_F(FinderTest, TriesOneAgainWhenAsked) {
  const auto crashes = InstallCrashes();
  InstallExample();
  EXPECT_EQ(Find(), 2);
  EXPECT_EQ(Find(), 0);
  Forget(remembered, crashes.getFullPathName());
  EXPECT_EQ(Find(), 1);
  EXPECT_EQ(list->getNumTypes(), 1);
  EXPECT_EQ(list->getBlacklistedFiles().size(), 1);
}

TEST_F(FinderTest, SaysWhichHadNothingInThem) {
  InstallExample();
  const auto other = plugins_.getChildFile("Other computer's.vst3");
  other.createDirectory();
  Find();
  EXPECT_EQ(empty.joinIntoString(" "), other.getFullPathName());
  EXPECT_EQ(Find(), 1);
  EXPECT_EQ(empty.joinIntoString(" "), other.getFullPathName());
}

TEST_F(FinderTest, OneThatIsInTwoOfTheFoldersIsFoundOnce) {
  InstallExample("Inside/Example");
  juce::FileSearchPath folders;
  for (const char* const each : {"Inside", "", "Inside", "Gone"})
    folders.add(plugins_.getChildFile(each));
  EXPECT_EQ(Find(folders), 1);
  EXPECT_EQ(list->getNumTypes(), 1);
}

TEST_F(FinderTest, OneThatALinkLeadsToIsFoundOnce) {
  const auto example = InstallExample();
  ASSERT_TRUE(example.createSymbolicLink(plugins_.getChildFile("Alias.vst3"), false));
  EXPECT_EQ(Find(), 1);
  EXPECT_EQ(list->getNumTypes(), 1);
}

TEST_F(FinderTest, FindsOnesInAFolderThatALinkLeadsTo) {
  InstallExample("Elsewhere/Example");
  ASSERT_TRUE(plugins_.getChildFile("Here").createDirectory().wasOk());
  ASSERT_TRUE(plugins_.getChildFile("Elsewhere")
                  .createSymbolicLink(plugins_.getChildFile("Here/There"), false));
  EXPECT_EQ(Find("Here"), 1);
}

// Down every way through them there would be thousands of folders.
TEST_F(FinderTest, AFolderThatLeadsBackToItselfIsLookedInOnce) {
  InstallExample("Deep/Example");
  for (const char* const each : {"One", "Two", "Deep/Three"})
    ASSERT_TRUE(plugins_.createSymbolicLink(plugins_.getChildFile(each), false));
  int looked = 0;
  go_on = [&](const auto&) { return ++looked < 100; };
  EXPECT_EQ(Find(), 1);
  EXPECT_EQ(list->getNumTypes(), 1);
  EXPECT_LT(looked, 10);
}

TEST_F(FinderTest, GoesOnFromWhereItWasStopped) {
  const auto one = InstallExample("One"), two = InstallExample("Two");
  go_on = [&](const auto& path) { return path != two.getFullPathName(); };
  EXPECT_EQ(Find(), 1);
  go_on = [](const auto&) { return true; };
  EXPECT_EQ(Find(), 1);
  EXPECT_EQ(list->getNumTypes(), 2);
}

TEST_F(FinderTest, ForgetsNothingIfItIsStoppedAsItLooks) {
  InstallExample();
  InstallCrashes();
  Find();
  go_on = [](const auto&) { return false; };
  EXPECT_EQ(Find(), 0);
  go_on = [](const auto&) { return true; };
  EXPECT_EQ(Find(), 0);
  EXPECT_EQ(list->getNumTypes(), 1);
}

}  // namespace
}  // namespace engine
