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
  Scanner scanner_{Runfile("SCAN_PLUGIN")};
};

class FinderTest : public ::testing::Test {
 protected:
  FinderTest() { plugins_.createDirectory(); }
  ~FinderTest() override { folder_.deleteRecursively(); }

  juce::File InstallExample(const juce::String& name = "Example") {
    const auto bundle = plugins_.getChildFile(name + ".vst3");
    EXPECT_TRUE(Runfile("EXAMPLE").copyDirectoryTo(bundle));
    const auto binary = bundle.getChildFile("Contents/x86_64-linux/Example.so");
    EXPECT_TRUE(binary.moveFileTo(binary.getSiblingFile(name + ".so")));
    return bundle;
  }
  juce::File InstallCrashes() {
    const auto bundle = plugins_.getChildFile("Crashes.vst3");
    const auto binary = bundle.getChildFile("Contents/x86_64-linux/Crashes.so");
    EXPECT_TRUE(binary.getParentDirectory().createDirectory().wasOk());
    EXPECT_TRUE(Runfile("CRASHES").copyFileTo(binary));
    return bundle;
  }

  // What an app does each time it opens. Returns the plug-ins it opened.
  int Find() {
    int opened = 0;
    list = std::make_unique<juce::KnownPluginList>();
    list->setCustomScanner(std::make_unique<Counting>(opened));
    FindPlugins(*list, format, juce::FileSearchPath(plugins_.getFullPathName()), remembered);
    list->setCustomScanner(nullptr);
    return opened;
  }

  const juce::ScopedJuceInitialiser_GUI juce_;
  juce::VST3PluginFormatHeadless format;
  std::unique_ptr<juce::KnownPluginList> list;

 private:
  const juce::File folder_ =
      juce::File(std::getenv("TEST_TMPDIR")).getNonexistentChildFile("f", "");
  const juce::File plugins_ = folder_.getChildFile("plugins");

 protected:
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

}  // namespace
}  // namespace engine
