#include <gtest/gtest.h>

#include <atomic>
#include <cstdlib>
#include <functional>
#include <map>
#include <mutex>
#include <set>

#include "domains/media/libs/engine/finder.h"

namespace engine {
namespace {

// Opens nothing, so that this can run with the sanitizers.
class Fake final : public juce::KnownPluginList::CustomScanner {
 public:
  // Gets how often this one was opened before. Whether it is fine.
  using Opens = std::function<bool(int before, const std::function<bool()>& stopped)>;

  bool findPluginTypesFor(juce::AudioPluginFormat&,
                          juce::OwnedArray<juce::PluginDescription>& found,
                          const juce::String& plugin) override {
    const auto name = juce::File(plugin).getFileNameWithoutExtension();
    const auto before = [&] {
      const std::scoped_lock lock(counting_);
      return opened[name]++;
    }();
    if (!opens.at(name)(before, [this] { return shouldExit(); })) return false;
    auto* const one = found.add(new juce::PluginDescription());
    one->name = name;
    one->fileOrIdentifier = plugin;
    return true;
  }

  std::map<juce::String, Opens> opens;
  std::map<juce::String, int> opened;

 private:
  std::mutex counting_;
};

class FinderPoolTest : public ::testing::Test {
 protected:
  ~FinderPoolTest() override { folder_.deleteRecursively(); }

  void Install(const juce::String& name, Fake::Opens opens) {
    EXPECT_TRUE(plugins_.getChildFile(name + ".vst3").createDirectory().wasOk());
    scanner.opens[name] = std::move(opens);
  }
  void Find(const GoOn& go_on = [](const auto&) { return true; }) {
    scanner.opened.clear();
    FindPlugins(list, scanner, format_, juce::FileSearchPath(plugins_.getFullPathName()),
                folder_.getChildFile("plugins.xml"), go_on);
  }

  const juce::ScopedJuceInitialiser_GUI juce_;
  Fake scanner;
  juce::KnownPluginList list;

 private:
  const juce::File folder_ =
      juce::File(std::getenv("TEST_TMPDIR")).getNonexistentChildFile("f", "");
  const juce::File plugins_ = folder_.getChildFile("plugins");
  juce::VST3PluginFormatHeadless format_;
};

constexpr int kPatienceMs = 20000;

TEST_F(FinderPoolTest, OpensSeveralAtOnce) {
  juce::WaitableEvent one(true), two(true);
  Install("One", [&](int, const auto&) { return one.signal(), two.wait(kPatienceMs); });
  Install("Two", [&](int, const auto&) { return two.signal(), one.wait(kPatienceMs); });
  Find();
  EXPECT_EQ(scanner.opened["One"], 1);
  EXPECT_EQ(scanner.opened["Two"], 1);
  EXPECT_EQ(list.getNumTypes(), 2);
}

// Two that want the same file, say.
TEST_F(FinderPoolTest, SkipsOnlyOneThatBreaksAloneToo) {
  juce::WaitableEvent one(true), two(true);
  std::atomic<int> open = 0;
  const auto alone = [&] {
    const bool is = ++open == 1;
    juce::Thread::sleep(20);
    return --open, is;
  };
  Install("One", [&](int before, const auto&) {
    return before == 0 ? (one.signal(), two.wait(kPatienceMs), false) : alone();
  });
  Install("Two", [&](int before, const auto&) {
    return before == 0 ? (two.signal(), one.wait(kPatienceMs), false) : alone();
  });
  // Behind those, and alone once they are over, or beside one of them.
  Install("Zero", [](int, const auto&) { return false; });
  std::set<int> done;
  Find([&](const auto& search) { return done.insert(search.done), true; });
  EXPECT_EQ(scanner.opened["One"], 2);
  EXPECT_EQ(scanner.opened["Two"], 2);
  EXPECT_EQ(list.getNumTypes(), 2);
  ASSERT_EQ(list.getBlacklistedFiles().size(), 1);
  EXPECT_TRUE(list.getBlacklistedFiles()[0].endsWith("Zero.vst3"));
  EXPECT_LE(*done.rbegin(), 3);
}

TEST_F(FinderPoolTest, StopsThoseThatAreOpen) {
  const auto until_stopped = [](int, const auto& stopped) {
    while (!stopped()) juce::Thread::sleep(5);
    return false;
  };
  Install("One", until_stopped);
  Install("Two", until_stopped);
  int looks = 0;
  Find([&](const auto&) { return ++looks < 5; });
  EXPECT_EQ(list.getNumTypes(), 0);
  EXPECT_TRUE(list.getBlacklistedFiles().isEmpty());
}

}  // namespace
}  // namespace engine
