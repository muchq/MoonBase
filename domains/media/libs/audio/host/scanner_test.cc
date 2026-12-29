#include "domains/media/libs/audio/host/scanner.h"

#include <gtest/gtest.h>

#include <cstdlib>
#include <memory>

namespace audio::host {
namespace {

juce::File Runfile(const char* variable) {
  return juce::File::getCurrentWorkingDirectory().getChildFile(std::getenv(variable));
}

class ScannerTest : public ::testing::Test {
 protected:
  ScannerTest() { folder_.createDirectory(); }
  ~ScannerTest() override { folder_.deleteRecursively(); }

  // A folder of plug-ins, like the ones a player has.
  juce::String InstallExample() {
    const auto bundle = folder_.getChildFile("Example.vst3");
    EXPECT_TRUE(Runfile("EXAMPLE").copyDirectoryTo(bundle));
    return bundle.getFullPathName();
  }
  juce::String InstallBroken(const char* variable, const juce::String& name) {
    const auto bundle = folder_.getChildFile(name + ".vst3");
    const auto binary = bundle.getChildFile("Contents/x86_64-linux/" + name + ".so");
    EXPECT_TRUE(binary.getParentDirectory().createDirectory().wasOk());
    EXPECT_TRUE(Runfile(variable).copyFileTo(binary));
    return bundle.getFullPathName();
  }

  void Scan(const juce::File& program = Runfile("SCAN_PLUGIN"),
            juce::RelativeTime patience = juce::RelativeTime::seconds(30)) {
    list.setCustomScanner(std::make_unique<Scanner>(program, patience));
    juce::PluginDirectoryScanner scan(list, format, juce::FileSearchPath(folder_.getFullPathName()),
                                      true, juce::File());
    juce::String name;
    while (scan.scanNextFile(true, name)) {
    }
    failed = scan.getFailedFiles();
  }

  const juce::ScopedJuceInitialiser_GUI juce_;
  juce::VST3PluginFormatHeadless format;
  juce::KnownPluginList list;
  juce::StringArray failed;

 private:
  const juce::File folder_ =
      juce::File(std::getenv("TEST_TMPDIR")).getNonexistentChildFile("p", "");
};

TEST_F(ScannerTest, FindsAPlugin) {
  const auto example = InstallExample();
  Scan();
  ASSERT_EQ(list.getNumTypes(), 1);
  const auto found = list.getTypes()[0];
  EXPECT_EQ(found.name, "Example");
  EXPECT_EQ(found.fileOrIdentifier, example);
  EXPECT_TRUE(found.isInstrument);
  EXPECT_TRUE(list.getBlacklistedFiles().isEmpty());
}

TEST_F(ScannerTest, SkipsAPluginThatCrashesAndFindsTheRest) {
  const auto crashes = InstallBroken("CRASHES", "Crashes");
  InstallExample();
  Scan();
  EXPECT_EQ(list.getNumTypes(), 1);
  EXPECT_EQ(list.getBlacklistedFiles().joinIntoString(" "), crashes);
}

TEST_F(ScannerTest, SkipsAPluginThatHangsAndFindsTheRest) {
  const auto hangs = InstallBroken("HANGS", "Hangs");
  InstallExample();
  Scan(Runfile("SCAN_PLUGIN"), juce::RelativeTime::seconds(5));
  EXPECT_EQ(list.getNumTypes(), 1);
  EXPECT_EQ(list.getBlacklistedFiles().joinIntoString(" "), hangs);
}

// Or a broken install of the app would skip every plug-in there is, for good.
TEST_F(ScannerTest, AScannerThatCannotRunBlamesNoPlugin) {
  const auto example = InstallExample();
  const juce::TemporaryFile text;
  ASSERT_TRUE(text.getFile().replaceWithText("not a program"));
  for (const auto& program : {juce::File("/nonexistent/scan_plugin"), text.getFile()}) {
    Scan(program);
    EXPECT_EQ(list.getNumTypes(), 0);
    EXPECT_TRUE(list.getBlacklistedFiles().isEmpty());
    EXPECT_EQ(failed.joinIntoString(" "), example);
  }
  Scan();
  EXPECT_EQ(list.getNumTypes(), 1);
}

TEST_F(ScannerTest, ACancelledScanStopsSoonAndBlamesNoPlugin) {
  const auto hangs = InstallBroken("HANGS", "Hangs");
  struct Job final : juce::ThreadPoolJob {
    Job(juce::AudioPluginFormat& f, const juce::String& p)
        : ThreadPoolJob("scan"), format(f), plugin(p) {}
    JobStatus runJob() override {
      started.signal();
      Scanner scanner(Runfile("SCAN_PLUGIN"));
      juce::OwnedArray<juce::PluginDescription> found;
      loaded = scanner.findPluginTypesFor(format, found, plugin);
      return jobHasFinished;
    }
    juce::AudioPluginFormat& format;
    const juce::String plugin;
    juce::WaitableEvent started;
    bool loaded = false;
  } job(format, hangs);
  juce::ThreadPool pool(juce::ThreadPoolOptions().withNumberOfThreads(1));
  pool.addJob(&job, false);
  ASSERT_TRUE(job.started.wait(10000));
  EXPECT_TRUE(pool.removeJob(&job, true, 10000));
  EXPECT_TRUE(job.loaded);
}

}  // namespace
}  // namespace audio::host
