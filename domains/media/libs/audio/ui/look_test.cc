#include "domains/media/libs/audio/ui/look.h"

#include <gtest/gtest.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <cstdlib>
#include <utility>
#include <vector>

#include "domains/media/libs/audio/testing/contrast.h"

namespace audio {
namespace {

using testing::Contrast;
using testing::LeastContrast;
using testing::Luminance;

class LookTest : public ::testing::Test {
  juce::ScopedJuceInitialiser_GUI juce_;
};
class ThemeTest : public LookTest, public ::testing::WithParamInterface<const look::Theme*> {
 protected:
  const look::Theme& theme = *GetParam();
  const juce::Colour cap = theme.caps.empty() ? juce::Colour() : theme.caps.front();
};
INSTANTIATE_TEST_SUITE_P(Themes, ThemeTest,
                         ::testing::Values(&look::kDay, &look::kNight, &look::kRust, &look::kSlate,
                                           &look::kChalk),
                         [](const auto& info) {
                           return info.param == &look::kDay     ? "Day"
                                  : info.param == &look::kNight ? "Night"
                                  : info.param == &look::kRust  ? "Rust"
                                  : info.param == &look::kSlate ? "Slate"
                                                                : "Chalk";
                         });

// The mean of an area, as it shows on the panel.
juce::Colour Mean(const juce::Image& image, juce::Rectangle<int> area, juce::Colour behind) {
  float r = 0.0f, g = 0.0f, b = 0.0f;
  for (int y = area.getY(); y < area.getBottom(); ++y)
    for (int x = area.getX(); x < area.getRight(); ++x) {
      const auto pixel = behind.overlaidWith(image.getPixelAt(x, y));
      r += pixel.getFloatRed();
      g += pixel.getFloatGreen();
      b += pixel.getFloatBlue();
    }
  const auto count = static_cast<float>(area.getWidth() * area.getHeight());
  return juce::Colour::fromFloatRGBA(r / count, g / count, b / count, 1.0f);
}

TEST_P(ThemeTest, OneLightShadesEverything) {
  const juce::SharedResourcePointer<look::Parts> art;
  // Brightness just inside the top edge, over that just inside the bottom one.
  const auto lit = [](const juce::Image& image, int top, int bottom) {
    const auto at = [&](int y) {
      return Luminance(Mean(image, {image.getWidth() / 2 - 4, y, 8, 1}, juce::Colours::lightgrey));
    };
    return at(top) / at(bottom);
  };
  EXPECT_GT(lit(art->Dial(theme, 56, cap), 26, 84), 1.2f);   // The cap stands up,
  EXPECT_LT(lit(art->Dial(theme, 56, cap), 2, 109), 0.95f);  // in a well.
  EXPECT_GT(lit(art->Key(theme, 40, 56, false), 21, 90), 1.1f);
  EXPECT_LT(lit(art->Key(theme, 40, 56, true), 24, 90), 0.95f);  // Pressed in.
  EXPECT_GT(lit(art->Handle(88, 24, juce::Colours::purple), 2, 37), 1.5f);
}

TEST_P(ThemeTest, NoShadowIsCutOff) {
  const juce::SharedResourcePointer<look::Parts> art;
  for (const auto& image : {art->Key(theme, 40, 56, false), art->Key(theme, 32, 56, false),
                            art->Handle(88, 24, juce::Colours::darkred)}) {
    const int right = image.getWidth() - 1, bottom = image.getHeight() - 1;
    for (int y = 0; y <= bottom; ++y) EXPECT_LT(image.getPixelAt(right, y).getAlpha(), 12) << y;
    for (int x = 0; x <= right; ++x) EXPECT_LT(image.getPixelAt(x, bottom).getAlpha(), 12) << x;
  }
}

TEST_P(ThemeTest, MenusAreReadable) {
  EXPECT_GE(Contrast(theme.ink, theme.menu), 7.0f);
  EXPECT_GE(Contrast(theme.muted, theme.menu), 4.5f);
  EXPECT_GE(Contrast(theme.ink, theme.track), 7.0f);  // The one under the mouse.
}

TEST_P(ThemeTest, ABarOfMenusIsPlainAndReadable) {
  struct : juce::MenuBarModel {
    juce::StringArray getMenuBarNames() override { return {"File", "Edit"}; }
    juce::PopupMenu getMenuForIndex(int, const juce::String&) override { return {}; }
    void menuItemSelected(int, int) override {}
  } model;
  look::LookAndFeel looks(theme);
  juce::MenuBarComponent bar(&model);
  bar.setLookAndFeel(&looks);
  bar.setSize(300, 24);
  const auto shot = bar.createComponentSnapshot(bar.getLocalBounds());
  const auto empty = shot.getPixelAt(299, 12);
  for (const int y : {0, 23}) EXPECT_EQ(shot.getPixelAt(299, y), empty) << y;
  EXPECT_EQ(empty, theme.menu);
  int words = 0;
  for (int x = 0; x < 60; ++x)
    for (int y = 0; y < 24; ++y) words += Contrast(shot.getPixelAt(x, y), theme.menu) > 4.5f;
  EXPECT_GT(words, 10);
  bar.setLookAndFeel(nullptr);
}

TEST_P(ThemeTest, SoIsWhatIsTyped) {
  const look::LookAndFeel looks(theme);
  for (const int text :
       std::initializer_list<int>{juce::Label::textColourId, juce::Label::textWhenEditingColourId,
                                  juce::TextEditor::textColourId})
    EXPECT_EQ(looks.findColour(text), theme.ink) << text;
  if (theme.flat) EXPECT_GE(Contrast(theme.ink, theme.well), 7.0f);
}

TEST_P(ThemeTest, WhatIsLitIsReadable) { EXPECT_GE(Contrast(theme.name, theme.blue), 4.5f); }

TEST_P(ThemeTest, ProgressShows) {
  const look::LookAndFeel looks(theme);
  const auto done = looks.findColour(juce::ProgressBar::foregroundColourId);
  const auto left = looks.findColour(juce::ProgressBar::backgroundColourId);
  EXPECT_GT(Contrast(done, left), 3.0f);
}

// What is drawn on a key is as clear as on a card.
TEST_P(ThemeTest, KeysAreReadable) {
  const juce::SharedResourcePointer<look::Parts> art;
  const auto card =
      (theme.ink.getBrightness() < 0.5f ? juce::Colours::white : juce::Colours::black);
  for (int width : {40, 72, 88, 304})
    for (bool down : {false, true}) {
      juce::Image shown(juce::Image::RGB, 2 * width, 112, false);
      shown.clear(shown.getBounds(), card);
      if (theme.flat)
        shown.clear(shown.getBounds(), down ? theme.key_down : theme.key);
      else
        juce::Graphics(shown).drawImageAt(art->Key(theme, width, 56, down), 0, 0);
      const auto face = shown.getBounds().withSizeKeepingCentre(2 * width - 28, 48);
      EXPECT_GE(LeastContrast(shown, face, theme.ink), 7.0f) << width << down;
      EXPECT_GE(LeastContrast(shown, face, theme.muted), 4.5f) << width << down;
      EXPECT_GE(LeastContrast(shown, face, theme.blue), 3.0f) << width << down;
    }
}

// Over any light from under the knob.
TEST_P(ThemeTest, RingsShow) {
  const juce::SharedResourcePointer<look::Parts> art;
  auto caps = theme.caps;
  if (caps.empty()) caps.push_back({});
  for (const auto& each : caps) {
    const auto& dial = art->Dial(theme, 56, each);
    for (int turn = 0; turn < 64; ++turn) {
      const float angle = juce::MathConstants<float>::twoPi * static_cast<float>(turn) / 64.0f;
      const auto at = juce::Point<float>(56.0f, 56.0f).getPointOnCircumference(50.0f, angle);
      const auto under =
          theme.menu.overlaidWith(dial.getPixelAt(juce::roundToInt(at.x), juce::roundToInt(at.y)));
      EXPECT_GE(Contrast(theme.blue, under), 3.0f) << each.toString() << turn;
    }
  }
}

TEST_F(LookTest, LightFadesAwayBeforeItIsCutOff) {
  const juce::SharedResourcePointer<look::Parts> art;
  const auto& light = art->Glow(56, 56, 28.0f, juce::Colours::red);
  const auto alpha = [&](int out) {
    return light.getPixelAt(light.getWidth() / 2, 2 * look::kSpill - out).getAlpha();
  };
  EXPECT_GT(alpha(2), 60);
  for (int out = 2; out < 2 * look::kSpill; ++out) EXPECT_LE(alpha(out + 1), alpha(out)) << out;
  EXPECT_LT(alpha(2 * look::kSpill), 4);
}

// So that one card's knobs can be told from another's.
TEST_P(ThemeTest, NoTwoCapsLookAlike) {
  const juce::SharedResourcePointer<look::Parts> art;
  std::vector<juce::Colour> seen;
  for (const auto& cap : theme.caps) {
    const auto mean = theme.flat ? cap : Mean(art->Dial(theme, 56, cap), {40, 40, 32, 32}, {});
    for (const auto& other : seen) {
      const int apart = std::abs(mean.getRed() - other.getRed()) +
                        std::abs(mean.getGreen() - other.getGreen()) +
                        std::abs(mean.getBlue() - other.getBlue());
      EXPECT_GT(apart, 80) << mean.toString() << " and " << other.toString();
    }
    seen.push_back(mean);
  }
  if (&theme != &look::kDay) EXPECT_GE(seen.size(), 5u);
}

// As notes and meters are, also in the row of a black key.
TEST_P(ThemeTest, CapsShowOnWhatIsUnderThem) {
  if (!theme.flat) GTEST_SKIP();
  for (const auto& cap : theme.caps)
    for (const auto& under : {theme.well, theme.well.overlaidWith(theme.edge.withAlpha(0.45f))})
      EXPECT_GE(Contrast(cap, under), 3.0f) << cap.toString();
}

TEST_P(ThemeTest, DialogsAndTipsAreOfIt) {
  if (!theme.flat) GTEST_SKIP();
  const look::LookAndFeel look(theme);
  EXPECT_EQ(look.findColour(juce::AlertWindow::backgroundColourId), theme.menu);
  for (const auto& [text, under] :
       {std::pair<int, int>{juce::AlertWindow::textColourId, juce::AlertWindow::backgroundColourId},
        {juce::TextButton::textColourOffId, juce::TextButton::buttonColourId},
        {juce::TooltipWindow::textColourId, juce::TooltipWindow::backgroundColourId},
        {juce::TooltipWindow::textColourId, juce::BubbleComponent::backgroundColourId}})
    EXPECT_GE(Contrast(look.findColour(text), look.findColour(under)), 7.0f) << text;
}

TEST_F(LookTest, TextIsTheBundledTypeface) {
  EXPECT_EQ(look::Type().getTypefacePtr()->getName(), "Inter");
}

}  // namespace
}  // namespace audio
