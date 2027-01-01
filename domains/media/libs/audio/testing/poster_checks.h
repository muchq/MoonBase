#ifndef DOMAINS_MEDIA_LIBS_AUDIO_TESTING_POSTER_CHECKS_H
#define DOMAINS_MEDIA_LIBS_AUDIO_TESTING_POSTER_CHECKS_H

#include <gtest/gtest.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>

#include "domains/media/libs/audio/testing/contrast.h"
#include "domains/media/libs/audio/ui/about.h"
#include "domains/media/libs/audio/ui/brand.h"
#include "domains/media/libs/audio/ui/look.h"

// What the Mac installer shows of a plug-in or an app: its About, without the words. In $DOCS.
namespace audio::testing {

class PosterChecks {
 public:
  // Leaves `about` without its words and keys.
  PosterChecks(About& about, const look::Theme& theme) : theme_(theme), line_(about.line()) {
    // The rim of the glass is outside the picture.
    constexpr int kRim = 8;
    about.setSize(1000, 1000);
    const auto window = about.layout().window;
    about.setSize(1000 - window.getWidth() + kWidth + 2 * kRim,
                  1000 - window.getHeight() + kHeight + 2 * kRim);
    about.removeAllChildren();  // Even a hidden key leaves its glow.
    about.words = false;
    about.Set({.seconds = 4.0f});
    picture_ = about.createComponentSnapshot(about.getLocalBounds(), false, 2.0f)
                   .getClippedImage(about.layout().window.reduced(kRim) * 2);
    // Night's glow is the colour of its lit keys, and its blue is too pale for one.
    accent_ = theme.glow.isTransparent() ? theme.blue : theme.glow;
    const auto dark = juce::Colour(0xff120b2c), light = juce::Colours::white;
    on_accent_ = Contrast(accent_, dark) > Contrast(accent_, light) ? dark : light;
  }

  void WordsRead() const {
    const auto words = kWords * 2;
    EXPECT_GE(LeastContrast(picture_, words, theme_.ink), 4.5f);
    EXPECT_GE(LeastContrast(picture_, words, Brand::Quiet(theme_)), 4.5f);
    EXPECT_GE(Contrast(accent_, on_accent_), 4.5f);
    // The other buttons are a wash of ink, as LibraryView.swift has it.
    auto washed = picture_.createCopy();
    {
      juce::Graphics g(washed);
      g.setColour(theme_.ink.withAlpha(0.14f));
      g.fillAll();
    }
    EXPECT_GE(LeastContrast(washed, words, theme_.ink), 4.5f);
  }

  void SaysWhatItIs() const {
    const auto description = Description();
    EXPECT_TRUE(description.endsWithChar('.'))
        << "Say what it is and does under \"about\" in docs/poster.json: \"" << description << '"';
    // Three lines or so in the installer, above what is new.
    EXPECT_LE(description.length(), 180);
  }

  void IsUpToDate() const {
    if (const char* const dir = std::getenv("TEST_UNDECLARED_OUTPUTS_DIR")) {
      juce::FileOutputStream jpeg(juce::File(dir).getChildFile("poster.jpg"));
      juce::JPEGImageFormat format;
      format.setQuality(0.9f);
      EXPECT_TRUE(format.writeImageToStream(picture_, jpeg));
      juce::File(dir).getChildFile("poster.json").replaceWithText(Facts(), false, false, "\n");
    }
    const auto docs = Docs();
    const juce::String advice = "Copy poster.jpg and poster.json from test.outputs to docs/";
    EXPECT_EQ(docs.getChildFile("poster.json").loadFileAsString(), Facts()) << advice;
    const auto kept = juce::ImageFileFormat::loadFrom(docs.getChildFile("poster.jpg"));
    ASSERT_EQ(kept.getBounds(), picture_.getBounds()) << advice;
    // In blocks, since JPEG and another compiler each change a pixel here and there.
    constexpr int kBlock = 16;
    int changed = 0;
    for (int top = 0; top < kept.getHeight(); top += kBlock)
      for (int left = 0; left < kept.getWidth(); left += kBlock) {
        int apart[3] = {};
        for (int y = top; y < top + kBlock; ++y)
          for (int x = left; x < left + kBlock; ++x) {
            const auto a = kept.getPixelAt(x, y), b = picture_.getPixelAt(x, y);
            apart[0] += a.getRed() - b.getRed();
            apart[1] += a.getGreen() - b.getGreen();
            apart[2] += a.getBlue() - b.getBlue();
          }
        changed +=
            std::ranges::any_of(apart, [](int sum) { return std::abs(sum) > 2 * kBlock * kBlock; });
      }
    EXPECT_LE(changed, 5) << "blocks look different. " << advice;
  }

 private:
  // As PosterView.swift has them.
  static constexpr int kWidth = 880, kHeight = 560;
  inline static const juce::Rectangle<int> kWords{40, 40, 332, 480};

  static juce::File Docs() {
    return juce::File::getCurrentWorkingDirectory().getChildFile(std::getenv("DOCS"));
  }

  // What it is, in words that only docs/poster.json has.
  static juce::String Description() {
    return juce::JSON::parse(Docs().getChildFile("poster.json"))["about"].toString();
  }

  juce::String Facts() const {
    const auto hex = [](juce::Colour colour) { return "#" + colour.toDisplayString(false); };
    auto facts = std::make_unique<juce::DynamicObject>();
    facts->setProperty("line", line_);
    facts->setProperty("about", Description());
    facts->setProperty("ink", hex(theme_.ink));
    facts->setProperty("quiet", hex(Brand::Quiet(theme_)));
    facts->setProperty("accent", hex(accent_));
    facts->setProperty("onAccent", hex(on_accent_));
    return juce::JSON::toString(juce::var(facts.release())).replace("\r\n", "\n") + "\n";
  }

  const look::Theme theme_;
  const juce::String line_;
  juce::Image picture_;
  juce::Colour accent_, on_accent_;
};

}  // namespace audio::testing

#endif
