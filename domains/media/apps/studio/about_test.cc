#include "domains/media/apps/studio/about.h"

#include <gtest/gtest.h>

namespace studio {
namespace {

Finds Found() {
  juce::PluginDescription plugin;
  plugin.name = "Moono";
  plugin.version = "1.2.0";
  plugin.manufacturerName = "MuchQ";
  plugin.pluginFormatName = "VST3";
  return {{plugin}, {{"/home/player/.vst3/Bad.vst3", true}, {"/home/player/Empty.vst3", false}}};
}

TEST(DetailsTest, SaysWhatIsHereButNotWhere) {
  const juce::ScopedJuceInitialiser_GUI juce;
  const auto text = Details({{}, "Speakers", 44100, 128, {128}, {{"Keys", true, 1, 1}}}, Found());
  for (const char* const each :
       {"MuchQ Studio 0.", "Speakers, 44.1 kHz, 128 samples", "Keys", "- Moono 1.2.0, MuchQ, VST3",
        "- Bad.vst3 crashed or hung", "- Empty.vst3 has nothing in it"})
    EXPECT_TRUE(text.contains(each)) << each << " in " << text;
  EXPECT_TRUE(text.contains(juce::SystemStats::getOperatingSystemName()));
  EXPECT_FALSE(text.contains("player")) << text;
  EXPECT_TRUE(Details({}, {}).contains("No sound output"));
}

class AboutPageTest : public ::testing::Test {
 protected:
  AboutPageTest() {
    page.browse = [this](const auto& url) { opened = url.toString(false); };
    page.copy = [this](const auto& text) { copied = text; };
  }
  void Press(const char* id) {
    std::function<juce::Component*(juce::Component&)> find =
        [&](juce::Component& in) -> juce::Component* {
      for (auto* const each : in.getChildren()) {
        if (each->getComponentID() == id) return each;
        if (auto* const found = find(*each)) return found;
      }
      return nullptr;
    };
    auto* const key = dynamic_cast<juce::Button*>(find(page));
    ASSERT_NE(key, nullptr) << id;
    key->onClick();
  }
  juce::String Showing() const {
    EXPECT_EQ(page.getNumChildComponents(), 1);
    return page.getChildComponent(0)->getComponentID();
  }

  const juce::ScopedJuceInitialiser_GUI juce_;
  juce::String opened, copied;
  int closed = 0;
  AboutPage page{"These details", [this] { ++closed; }};
};

TEST_F(AboutPageTest, LeadsToTheSourceAndToWhereToReport) {
  Press("about source");
  EXPECT_EQ(opened, "https://github.com/muchq/MoonBase");
  Press("about problem");
  EXPECT_EQ(opened, "https://github.com/muchq/MoonBase/issues/new");
  Press("about copy");
  EXPECT_EQ(copied, "These details");
  EXPECT_TRUE(page.getChildComponent(0)->getTitle().startsWith("About MuchQ Studio"));
}

TEST_F(AboutPageTest, ComesBackFromTheLicensesAndThenCloses) {
  Press("about licenses");
  EXPECT_EQ(Showing(), "licenses");
  EXPECT_EQ(closed, 0);
  Press("license MuchQ Studio");  // There are its own terms too.
  Press("sheet close");
  EXPECT_EQ(Showing(), "about");
  EXPECT_EQ(closed, 0);
  Press("sheet close");
  EXPECT_EQ(closed, 1);
}

}  // namespace
}  // namespace studio
