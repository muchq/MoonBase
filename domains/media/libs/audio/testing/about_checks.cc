#include <gtest/gtest.h>

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <utility>

#include "domains/media/libs/audio/ui/product.h"

// Whether what a plug-in says about itself is true of the build.
namespace audio {
namespace {

std::string Read(const std::string& path) {
  std::ifstream file(path);
  return {std::istreambuf_iterator<char>(file), {}};
}

TEST(AboutTest, SaysTheVersionInTheBundles) {
  const auto shown = "<string>" + ThisProduct().version.toStdString() + "</string>";
  std::istringstream bundles(std::getenv("BUNDLES"));
  int count = 0;
  for (std::string bundle; bundles >> bundle; ++count) {
    const auto plist = Read(bundle + "/Contents/Info.plist");
    for (const char* key : {"CFBundleShortVersionString", "CFBundleVersion"})
      EXPECT_NE(plist.find("<key>" + std::string(key) + "</key>" + shown), std::string::npos)
          << key << " in " << plist;
  }
  EXPECT_EQ(count, 2);
}

// Only a plug-in that declares a version is released, and the rest are 0.0.1.
TEST(AboutTest, TheChangelogKnowsThisVersion) {
  const auto product = ThisProduct();
  const auto lines = juce::StringArray::fromLines(product.changes);
  const auto heading = "## " + (product.version == "0.0.1" ? "Unreleased" : product.version);
  const int at = lines.indexOf(heading);
  ASSERT_GE(at, 0) << "CHANGELOG.md has no \"" << heading << "\"";
  int entries = 0;
  for (int i = at + 1; i < lines.size() && !lines[i].startsWith("## "); ++i)
    entries += lines[i].startsWith("- ");
  EXPECT_GT(entries, 0) << "Nothing under " << heading;
}

// Every repository that anything in the plug-in comes from.
TEST(AboutTest, EverythingBundledHasANotice) {
  // Its notice, and words from its license.
  const std::map<std::string, std::pair<std::string, const char*>> notices{
      {"", {"This plug-in", "Apache License"}},
      {"@@+http_archive+inter", {"Inter", "SIL OPEN FONT LICENSE"}},
      {"@@rules_juce++http_archive+juce", {"JUCE", "AFFERO"}},
  };
  // Not in it: build rules, and headers and stubs for what is on the player's own system.
  const std::set<std::string> elsewhere{
      "@@platforms",
      "@@rules_cc+",
      "@@rules_juce+",
      "@@rules_juce++linux_deps+juce_linux",
      "@@rules_juce++juce_notices+juce_notices",
  };
  std::set<std::string> found;
  std::istringstream labels(Read(std::getenv("BUNDLED")));
  for (std::string label; labels >> label;) found.insert(label.substr(0, label.find("//")));
  const auto terms = Notices();
  for (const auto& repository : found) {
    if (elsewhere.contains(repository)) continue;
    const auto notice = notices.find(repository);
    ASSERT_NE(notice, notices.end())
        << repository << " is bundled: add its terms to ui/notices.cc, and it to this list";
    EXPECT_TRUE(std::ranges::any_of(terms, [&](const Notice& each) {
      return each.name.toStdString() == notice->second.first &&
             each.text.contains(notice->second.second);
    })) << notice->second.first;
  }
  EXPECT_TRUE(found.contains("@@rules_juce++http_archive+juce")) << "Is this list still right?";
}

}  // namespace
}  // namespace audio
