#include "domains/media/libs/audio/host/scanner.h"

#include <gtest/gtest.h>
#include <sys/resource.h>

#include <csignal>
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

  juce::File Program(const juce::String& text) {
    const auto program = folder_.getNonexistentChildFile("program", "");
    EXPECT_TRUE(program.replaceWithText(text, false, false, "\n"));
    EXPECT_TRUE(program.setExecutePermission(true));
    return program;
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

// As juce::ChildProcess says of a program it can't find.
TEST_F(ScannerTest, SkipsAPluginThatExitsAndFindsTheRest) {
  const auto exits = InstallBroken("EXITS", "Exits");
  InstallExample();
  Scan();
  EXPECT_EQ(list.getNumTypes(), 1);
  EXPECT_EQ(list.getBlacklistedFiles().joinIntoString(" "), exits);
}

// Or a broken install of the app would skip every plug-in there is, for good.
TEST_F(ScannerTest, AScannerThatCannotRunBlamesNoPlugin) {
  const auto example = InstallExample();
  for (const auto& program :
       {juce::File("/nonexistent/scan_plugin"), Program("not a program"),
        Program("#!/bin/sh\nexit 127\n"), Program("#!/bin/sh\nkill -9 $$\n")}) {
    Scan(program);
    EXPECT_EQ(list.getNumTypes(), 0);
    EXPECT_TRUE(list.getBlacklistedFiles().isEmpty());
    EXPECT_EQ(failed.joinIntoString(" "), example);
  }
  Scan();
  EXPECT_EQ(list.getNumTypes(), 1);
}

TEST_F(ScannerTest, AFullDiskBlamesNoPlugin) {
  const auto example = InstallExample();
  // Files can be made, but nothing written to them, here or in scan_plugin.
  rlimit before;
  ASSERT_EQ(getrlimit(RLIMIT_FSIZE, &before), 0);
  const rlimit full{0, before.rlim_max};
  const auto handler = std::signal(SIGXFSZ, SIG_IGN);
  ASSERT_EQ(setrlimit(RLIMIT_FSIZE, &full), 0);
  Scan();
  setrlimit(RLIMIT_FSIZE, &before);
  std::signal(SIGXFSZ, handler);
  EXPECT_EQ(list.getNumTypes(), 0);
  EXPECT_TRUE(list.getBlacklistedFiles().isEmpty());
  EXPECT_EQ(failed.joinIntoString(" "), example);
}

TEST_F(ScannerTest, KeepsWhatItFoundIfTheScannerHangsOnItsWayOut) {
  InstallExample();
  Scan(Program("#!/bin/sh\n'" + Runfile("SCAN_PLUGIN").getFullPathName() +
               "' \"$@\"\nexec sleep 1000\n"),
       juce::RelativeTime::seconds(5));
  EXPECT_EQ(list.getNumTypes(), 1);
  EXPECT_TRUE(list.getBlacklistedFiles().isEmpty());
}

TEST_F(ScannerTest, AHungScanEndsWithoutTheApp) {
  const auto hangs = InstallBroken("HANGS", "Hangs");
  const juce::TemporaryFile report;
  juce::ChildProcess scan;
  ASSERT_TRUE(scan.start(juce::StringArray{Runfile("SCAN_PLUGIN").getFullPathName(), "VST3", hangs,
                                           report.getFile().getFullPathName(), "2"}));
  EXPECT_FALSE(scan.waitForProcessToFinish(1000));
  EXPECT_TRUE(scan.waitForProcessToFinish(10000));
  scan.kill();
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
