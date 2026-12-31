#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>

#include "domains/media/libs/audio/testing/editor_test.h"
#include "domains/media/libs/audio/ui/about.h"
#include "domains/media/libs/audio/ui/brand.h"
#include "domains/media/libs/audio/ui/editor.h"

// What the Mac installer shows of a plug-in: its About, without the words.
namespace audio::testing {
namespace {

// As PosterView.swift has them.
constexpr int kWidth = 880, kHeight = 560;
const juce::Rectangle<int> kWords{40, 40, 332, 480};

class PosterTest : public EditorTest {
 protected:
  PosterTest() {
    for (const auto& each : Items(dynamic_cast<Editor&>(*editor).More()))
      if (each.text.startsWith("About")) each.action();
    for (auto* child : editor->getChildren())
      if (auto* const found = dynamic_cast<About*>(child)) about = found;
    // The rim of the glass is outside the picture.
    constexpr int kRim = 8;
    about->setSize(1000, 1000);
    const auto window = about->layout().window;
    about->setSize(1000 - window.getWidth() + kWidth + 2 * kRim,
                   1000 - window.getHeight() + kHeight + 2 * kRim);
    about->removeAllChildren();  // Even a hidden key leaves its glow.
    about->words = false;
    about->Set({.seconds = 4.0f});
    picture = Picture(*about, 2.0f).getClippedImage(about->layout().window.reduced(kRim) * 2);
    // Night's glow is the colour of its lit keys, and its blue is too pale for one.
    accent = Theme().glow.isTransparent() ? Theme().blue : Theme().glow;
    const auto dark = juce::Colour(0xff120b2c), light = juce::Colours::white;
    on_accent = Contrast(accent, dark) > Contrast(accent, light) ? dark : light;
  }

  static juce::File Docs() {
    return juce::File::getCurrentWorkingDirectory().getChildFile(std::getenv("DOCS"));
  }

  /// What the plug-in is, in words that only docs/poster.json has.
  static juce::String Description() {
    return juce::JSON::parse(Docs().getChildFile("poster.json"))["about"].toString();
  }

  juce::String Facts() const {
    const auto hex = [](juce::Colour colour) { return "#" + colour.toDisplayString(false); };
    auto facts = std::make_unique<juce::DynamicObject>();
    facts->setProperty("line", about->line());
    facts->setProperty("about", Description());
    facts->setProperty("ink", hex(Theme().ink));
    facts->setProperty("quiet", hex(Brand::Quiet(Theme())));
    facts->setProperty("accent", hex(accent));
    facts->setProperty("onAccent", hex(on_accent));
    return juce::JSON::toString(juce::var(facts.release())).replace("\r\n", "\n") + "\n";
  }

  About* about = nullptr;
  juce::Image picture;
  juce::Colour accent, on_accent;
};

TEST_F(PosterTest, WordsRead) {
  const auto words = kWords * 2;
  EXPECT_GE(LeastContrast(picture, words, Theme().ink), 4.5f);
  EXPECT_GE(LeastContrast(picture, words, Brand::Quiet(Theme())), 4.5f);
  EXPECT_GE(Contrast(accent, on_accent), 4.5f);
  // The other buttons are a wash of ink, as LibraryView.swift has it.
  auto washed = picture.createCopy();
  {
    juce::Graphics g(washed);
    g.setColour(Theme().ink.withAlpha(0.14f));
    g.fillAll();
  }
  EXPECT_GE(LeastContrast(washed, words, Theme().ink), 4.5f);
}

TEST_F(PosterTest, SaysWhatThePluginIs) {
  const auto description = Description();
  EXPECT_TRUE(description.endsWithChar('.'))
      << "Say what it is and does under \"about\" in docs/poster.json: \"" << description << '"';
  // Three lines or so in the installer, above what is new.
  EXPECT_LE(description.length(), 120);
}

TEST_F(PosterTest, TheInstallersIsUpToDate) {
  if (const char* const dir = std::getenv("TEST_UNDECLARED_OUTPUTS_DIR")) {
    juce::FileOutputStream jpeg(juce::File(dir).getChildFile("poster.jpg"));
    juce::JPEGImageFormat format;
    format.setQuality(0.9f);
    EXPECT_TRUE(format.writeImageToStream(picture, jpeg));
    juce::File(dir).getChildFile("poster.json").replaceWithText(Facts(), false, false, "\n");
  }
  const auto docs = Docs();
  const juce::String advice = "Copy poster.jpg and poster.json from test.outputs to docs/";
  EXPECT_EQ(docs.getChildFile("poster.json").loadFileAsString(), Facts()) << advice;
  const auto kept = juce::ImageFileFormat::loadFrom(docs.getChildFile("poster.jpg"));
  ASSERT_EQ(kept.getBounds(), picture.getBounds()) << advice;
  // In blocks, since JPEG and another compiler each change a pixel here and there.
  constexpr int kBlock = 16;
  int changed = 0;
  for (int top = 0; top < kept.getHeight(); top += kBlock)
    for (int left = 0; left < kept.getWidth(); left += kBlock) {
      int apart[3] = {};
      for (int y = top; y < top + kBlock; ++y)
        for (int x = left; x < left + kBlock; ++x) {
          const auto a = kept.getPixelAt(x, y), b = picture.getPixelAt(x, y);
          apart[0] += a.getRed() - b.getRed();
          apart[1] += a.getGreen() - b.getGreen();
          apart[2] += a.getBlue() - b.getBlue();
        }
      changed +=
          std::ranges::any_of(apart, [](int sum) { return std::abs(sum) > 2 * kBlock * kBlock; });
    }
  EXPECT_LE(changed, 5) << "blocks look different. " << advice;
}

}  // namespace
}  // namespace audio::testing
