#include "domains/media/libs/audio/testing/editor_test.h"

#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <cstdlib>
#include <string>

#include "domains/media/apps/squish/scene.h"
#include "domains/media/libs/audio/ui/brand.h"
#include "domains/media/libs/audio/ui/editor.h"

namespace squish {
namespace {

constexpr int kRate = 48000;

class SceneTest : public audio::testing::EditorTest {
 protected:
  SceneTest() { plugin->prepareToPlay(kRate, 1600); }

  void Set(const juce::String& id, float value) {
    auto& parameter = Parameter(id);
    parameter.setValueNotifyingHost(parameter.convertTo0to1(value));
  }

  void Connect() {
    ASSERT_TRUE(plugin->enableAllBuses());
    plugin->prepareToPlay(kRate, 1600);
  }

  // A tone, for as many frames of the picture, and another in the sidechain if there is one.
  // Levels are in decibels.
  void Play(int frames, float level_db, float side_db = -200.0f, bool bypassed = false) {
    juce::AudioBuffer<float> audio(plugin->getTotalNumInputChannels(), kRate / 30);
    juce::MidiBuffer midi;
    for (int f = 0; f < frames; ++f) {
      for (int i = 0; i < audio.getNumSamples(); ++i) {
        const float wave = std::sin(static_cast<float>(played_++ % 48) * 0.1308997f);
        for (int c = 0; c < audio.getNumChannels(); ++c)
          audio.setSample(
              c, i, juce::Decibels::decibelsToGain(c < 2 ? level_db : side_db, -150.0f) * wave);
      }
      bypassed ? plugin->processBlockBypassed(audio, midi) : plugin->processBlock(audio, midi);
      scene.timerCallback();
    }
  }

  float Shape() const { return scene.Moon().getWidth() / scene.Moon().getHeight(); }

  // Presses the left button at `from`, moves `up` and lets go.
  void Drag(juce::Point<float> from, float up) {
    const auto to = from.translated(0.0f, -up);
    const auto now = juce::Time::getCurrentTime();
    const juce::MouseEvent moved(juce::Desktop::getInstance().getMainMouseSource(), to,
                                 juce::ModifierKeys::leftButtonModifier, 0.0f, 0.0f, 0.0f, 0.0f,
                                 0.0f, &scene, &scene, now, from, now, 1, true);
    AsMouse().mouseDown(Mouse(scene, from));
    AsMouse().mouseDrag(moved);
    AsMouse().mouseUp(moved);
  }
  juce::Component& AsMouse() { return scene; }

  // How much there is of either in a column of the levels, `back` frames ago.
  int Mist(int back) {
    return Column(back,
                  [](juce::Colour c) { return c.getBrightness() > 0.9f && c.getAlpha() > 170; });
  }
  int Night(int back) {
    return Column(back,
                  [](juce::Colour c) { return c.getBrightness() < 0.6f && c.getAlpha() > 170; });
  }
  template <typename Is>
  int Column(int back, Is is) {
    const auto area = scene.History();
    const float x = area.getRight() - (static_cast<float>(back) + 0.5f) * area.getWidth() / 150.0f;
    const auto picture = Picture(scene);
    int found = 0;
    for (int y = 0; y < juce::roundToInt(area.getBottom()); ++y)
      found += is(picture.getPixelAt(juce::roundToInt(x), y)) ? 1 : 0;
    return found;
  }

  void Save(const juce::String& name) {
    const char* const dir = std::getenv("TEST_UNDECLARED_OUTPUTS_DIR");
    if (dir == nullptr) return;
    juce::FileOutputStream out(juce::File(dir).getChildFile(name + ".png"));
    EXPECT_TRUE(juce::PNGImageFormat().writeImageToStream(Picture(*editor, 2.0f), out));
  }

  Scene& scene = Find<Scene>("scene");

 private:
  int played_ = 0;
};

TEST_F(SceneTest, TheMoonSitsWhereTheSoundIsOnTheCurve) {
  for (float db : {-40.0f, -18.0f, -6.0f, 0.0f}) {
    Play(40, -100.0f);
    Play(20, db);
    const auto foot = juce::Point(scene.Moon().getCentreX(), scene.Moon().getBottom());
    EXPECT_LT(foot.getDistanceFrom(scene.At(db)), 2.0f) << db;
  }
  // With no makeup, the curve is where the sound comes out.
  EXPECT_NEAR(scene.At(0.0f).y, scene.Height(-12.0f), 0.5f);
  EXPECT_NEAR(scene.At(-40.0f).y, scene.Height(-40.0f), 0.5f);
  EXPECT_NEAR(scene.At(-18.0f).y, scene.Height(-18.5f), 0.1f) << "In the middle of the knee";
}

TEST_F(SceneTest, TheMoonKeepsOffTheNumbers) {
  Play(20, -100.0f);
  EXPECT_GE(scene.Moon().getX(), scene.History().getRight() + 3.5f * audio::look::kGrid);
}

TEST_F(SceneTest, TheHarderItSqueezesTheFlatterTheMoon) {
  Play(20, -30.0f);
  float before = Shape();
  for (float threshold : {-10.0f, -20.0f, -40.0f}) {
    Set("threshold", threshold);
    Play(20, 0.0f);
    EXPECT_GT(Shape(), before + 0.1f) << threshold;
    before = Shape();
  }
  Play(20, 0.0f, -200.0f, true);
  Play(60, 0.0f, -200.0f, true);
  EXPECT_LT(Shape(), before - 0.3f) << "Bypassed, it isn't squeezed";
}

TEST_F(SceneTest, TheLevelsAreToTheScale) {
  Set("ratio", 1.0f);
  Set("makeup", 0.0f);
  Set("threshold", 0.0f);
  const float floor = scene.History().getBottom();
  for (float db : {-30.0f, -12.0f}) {
    Play(40, db);
    EXPECT_NEAR(Mist(20), floor - scene.Height(db), 6.0f) << db;
  }
}

// Which is how it looks when it ducks: more night for the kick, and less mist for the bass.
TEST_F(SceneTest, TheLevelsAreOfWhatItHearsAndWhatComesOut) {
  Connect();
  Set("sidechain", 1.0f);
  Set("threshold", -30.0f);
  Set("ratio", 8.0f);
  Play(20, -10.0f, -200.0f);
  const int before = Mist(3), night = Night(3);
  Play(20, -10.0f, -4.0f);
  EXPECT_LT(Mist(3), before - 40);
  EXPECT_GT(Night(3), night + 40);
}

// To set the line against, whatever else is there.
TEST_F(SceneTest, WhatItHearsShowsOverTheNightAndTheMist) {
  const auto edge = [&](float db) {
    const auto picture = Picture(scene);
    int found = 0;
    for (int y = -2; y <= 2; ++y)
      found += picture.getPixelAt(juce::roundToInt(scene.History().getRight()) - 12,
                                  juce::roundToInt(scene.Height(db)) + y) == kHeard;
    return found;
  };
  Set("makeup", 24.0f);
  Play(20, -30.0f);
  EXPECT_GE(edge(-30.0f), 1) << "Under the mist";
  Set("makeup", 0.0f);
  Connect();
  Set("sidechain", 1.0f);
  Set("threshold", -40.0f);
  Set("ratio", 20.0f);
  Play(20, -10.0f, -10.0f);
  EXPECT_GE(edge(-10.0f), 1) << "Under the night";
}

// A host's block can last longer than a frame.
TEST_F(SceneTest, AFrameWithNoBlockIsNotSilence) {
  for (int i = 0; i < 10; ++i) {
    Play(1, -10.0f);
    scene.timerCallback();
    scene.timerCallback();
  }
  EXPECT_GT(Mist(1), 100);
  EXPECT_GT(Mist(2), 100);
  EXPECT_GT(Mist(3), 100);
  for (int i = 0; i < 20; ++i) scene.timerCallback();
  EXPECT_LT(Mist(1), 8) << "Once the host has stopped";
}

TEST_F(SceneTest, NightIsTheLastFiveSeconds) {
  Play(1, -100.0f);
  const int none = Night(60);
  Play(10, 0.0f);
  Play(55, -100.0f);
  EXPECT_GT(Night(60), none + 20);
  Play(150, -100.0f);
  EXPECT_EQ(Night(60), none);
}

TEST_F(SceneTest, DraggingTheLineMovesTheThresholdWithTheMouse) {
  Drag(scene.Line().getCentre(), scene.Height(-18.0f) - scene.Height(-8.0f));
  EXPECT_NEAR(Value("threshold"), -8.0f, 0.2f);
  EXPECT_NEAR(scene.Line().getCentreY(), scene.Height(-8.0f), 1.0f);
  EXPECT_NEAR(Value("ratio"), 3.0f, 1e-3f);
  Drag(scene.Line().getCentre(), -1000.0f);
  EXPECT_EQ(Value("threshold"), -50.0f);
}

TEST_F(SceneTest, DraggingTheEndOfTheCurveMovesTheRatioWithTheMouse) {
  Set("knee", 0.0f);
  EXPECT_NEAR(scene.Bead().getCentreY(), scene.Height(-12.0f), 0.5f);
  Drag(scene.Bead().getCentre(), scene.Height(-12.0f) - scene.Height(-9.0f));
  EXPECT_NEAR(Value("ratio"), 2.0f, 0.05f);
  EXPECT_NEAR(scene.Bead().getCentreY(), scene.Height(-9.0f), 1.0f);
  EXPECT_NEAR(Value("threshold"), -18.0f, 0.01f);
  Drag(scene.Bead().getCentre(), 1000.0f);
  EXPECT_EQ(Value("ratio"), 1.0f);
  Drag(scene.Bead().getCentre(), -1000.0f);
  EXPECT_EQ(Value("ratio"), 20.0f);
}

TEST_F(SceneTest, TheEndOfTheCurveStaysUnderTheMouseInAWideKnee) {
  Set("knee", 24.0f);
  for (float threshold : {-2.0f, 0.0f}) {
    Set("threshold", threshold);
    Set("ratio", 3.0f);
    const auto bead = scene.Bead().getCentre();
    const float up = scene.Height(-1.0f) - scene.Height(-0.5f);
    Drag(bead, up);
    EXPECT_NEAR(scene.Bead().getCentreY(), bead.y - up, 0.5f) << threshold;
  }
}

// All ratios are alike there, so there is nowhere to drag it.
TEST_F(SceneTest, WithTheThresholdAtTheTopAndNoKneeTheRatioStays) {
  Set("knee", 0.0f);
  Set("threshold", 0.0f);
  Drag(scene.Bead().getCentre(), -30.0f);
  EXPECT_NEAR(Value("ratio"), 3.0f, 0.01f);
}

TEST_F(SceneTest, ADoubleClickPutsItBack) {
  Set("threshold", -40.0f);
  Set("ratio", 10.0f);
  AsMouse().mouseDoubleClick(Mouse(scene, scene.Line().getCentre()));
  EXPECT_NEAR(Value("threshold"), -18.0f, 0.01f);
  AsMouse().mouseDoubleClick(Mouse(scene, scene.Bead().getCentre()));
  EXPECT_NEAR(Value("ratio"), 3.0f, 0.01f);
}

TEST_F(SceneTest, TheHintSaysWhatTheMouseIsOver) {
  auto& hint = Find<juce::Label>("hint");
  const auto invitation = hint.getText();
  AsMouse().mouseMove(Mouse(scene, scene.Line().getCentre()));
  EXPECT_TRUE(hint.getText().startsWith("Threshold -18.0 dB")) << hint.getText();
  AsMouse().mouseMove(Mouse(scene, scene.Bead().getCentre()));
  EXPECT_TRUE(hint.getText().startsWith("Ratio 3.0:1")) << hint.getText();
  AsMouse().mouseExit(Mouse(scene, {}));
  EXPECT_EQ(hint.getText(), invitation);
  EXPECT_FALSE(AsMouse().hitTest(4, 4));
}

TEST_F(SceneTest, EveryKnobOfTheCurveRedrawsIt) {
  for (const char* id : {"threshold", "ratio", "knee"}) {
    const auto before = Picture(scene);
    const auto repaints = std::make_shared<audio::testing::RepaintRecorder::Areas>();
    scene.setCachedComponentImage(
        new audio::testing::RepaintRecorder(scene.getLocalBounds(), repaints));
    Set(id, Value(id) * 0.5f);
    EXPECT_FALSE(repaints->isEmpty()) << id;
    scene.setCachedComponentImage(nullptr);
    EXPECT_FALSE(Same(before, Picture(scene))) << id;
  }
}

TEST_F(SceneTest, ItSaysWhatItListensTo) {
  EXPECT_EQ(scene.Hears(), "Hears the track");
  Set("sidechain", 1.0f);
  Play(1, -10.0f);
  EXPECT_EQ(scene.Hears(), "No sidechain, so it hears the track");
  Connect();
  Play(40, -10.0f);
  EXPECT_EQ(scene.Hears(), "Hears the sidechain, which is silent");
  Play(1, -10.0f, -20.0f);
  EXPECT_EQ(scene.Hears(), "Hears the sidechain");
  // Kicks leave gaps.
  Play(20, -10.0f);
  EXPECT_EQ(scene.Hears(), "Hears the sidechain");
  Set("sidechain", 0.0f);
  EXPECT_EQ(scene.Hears(), "Hears the track");
  const auto room = scene.HearsArea().getWidth();
  for (const char* words :
       {"No sidechain, so it hears the track", "Hears the sidechain, which is silent"})
    EXPECT_LE(juce::GlyphArrangement::getStringWidth(Scene::Letters(), words), room) << words;
}

TEST_F(SceneTest, TheTagKeepsTheMostLongEnoughToRead) {
  EXPECT_EQ(scene.Reduction(), "0.0 dB");
  Play(20, 0.0f);
  EXPECT_NEAR(scene.Reduction().getFloatValue(), -12.0f, 0.2f);
  Play(1, -40.0f);
  const auto most = scene.Reduction();
  Play(30, -100.0f);
  EXPECT_EQ(scene.Reduction(), most);
  Play(60, -100.0f);
  EXPECT_EQ(scene.Reduction(), "0.0 dB");
}

TEST_F(SceneTest, ItsMarkIsASquishedMoon) {
  const auto mark = Picture(Find("brand"), 2.0f).getClippedImage(audio::Brand::Mark() * 2);
  const auto ink = [&](float x, float y) {
    return mark.getPixelAt(juce::roundToInt(x * static_cast<float>(mark.getWidth())),
                           juce::roundToInt(y * static_cast<float>(mark.getHeight())));
  };
  EXPECT_EQ(ink(0.1f, 0.62f), Theme().ink);
  EXPECT_EQ(ink(0.9f, 0.62f), Theme().ink);
  EXPECT_EQ(ink(0.5f, 0.2f).getAlpha(), 0) << "Between the moon and what is on it";
}

TEST(MeterTest, KeepsTheMostUntilItIsTaken) {
  Meter meter;
  meter.Add({.heard = 0.2f, .out = 0.4f, .reduction_db = 1.0f}, true);
  meter.Add({.heard = 0.5f, .out = 0.1f, .reduction_db = 0.0f}, false);
  EXPECT_FALSE(meter.sidechain());
  const auto most = meter.Take();
  ASSERT_TRUE(most.has_value());
  EXPECT_EQ(most->heard, 0.5f);
  EXPECT_EQ(most->out, 0.4f);
  EXPECT_EQ(most->reduction_db, 1.0f);
  EXPECT_FALSE(meter.Take().has_value());
  meter.Add({}, false);
  EXPECT_EQ(meter.Take().value().heard, 0.0f) << "Silence is something";
}

// For the README, and for looking at.
TEST_F(SceneTest, Pictures) {
  Save("initial");
  for (int bar = 0; bar < 5; ++bar)
    for (float db : {-4.0f, -14.0f, -9.0f, -20.0f, -6.0f, -11.0f})
      for (int f = 0; f < 5; ++f) Play(1, db - 1.5f * static_cast<float>(f));
  Play(3, -4.0f);
  Save("working");
  Connect();
  Set("sidechain", 1.0f);
  Set("threshold", -30.0f);
  Set("ratio", 8.0f);
  Set("attack", 0.001f);
  Set("release", 0.16f);
  for (int beat = 0; beat < 11; ++beat)
    for (int f = 0; f < 14; ++f)
      Play(1, -10.0f - 0.2f * static_cast<float>(f), -3.0f - 7.0f * static_cast<float>(f));
  Play(2, -10.0f, -3.0f);
  Save("ducking");
}

}  // namespace
}  // namespace squish
