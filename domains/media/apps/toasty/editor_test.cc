#include "domains/media/libs/audio/testing/editor_test.h"

#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "domains/media/apps/toasty/scene.h"
#include "domains/media/libs/audio/ui/brand.h"

namespace toasty {
namespace {

constexpr int kRate = 48000;

class SceneTest : public audio::testing::EditorTest {
 protected:
  SceneTest() { plugin->prepareToPlay(kRate, 1600); }

  void Set(const juce::String& id, float value) {
    auto& parameter = Parameter(id);
    parameter.setValueNotifyingHost(parameter.convertTo0to1(value));
  }

  // A tone, for as many frames of the picture. One cycle in each is enough to see how high it is.
  void Play(int frames, float level_db, bool bypassed = false) {
    juce::AudioBuffer<float> audio(2, 48);
    juce::MidiBuffer midi;
    for (int f = 0; f < frames; ++f) {
      for (int i = 0; i < audio.getNumSamples(); ++i)
        for (int c = 0; c < 2; ++c)
          audio.setSample(c, i,
                          juce::Decibels::decibelsToGain(level_db, -150.0f) *
                              std::sin(static_cast<float>(i) * 0.1308997f));
      bypassed ? plugin->processBlockBypassed(audio, midi) : plugin->processBlock(audio, midi);
      scene.timerCallback();
    }
  }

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

  // The slice's own colour, at a corner of it that the curve never reaches.
  juce::Colour Crumb() {
    const auto at = scene.Slice().getRelativePoint(0.2f, 0.3f).roundToInt();
    return Picture(scene).getPixelAt(at.x, at.y);
  }

  void Save(const juce::String& name) {
    const char* const dir = std::getenv("TEST_UNDECLARED_OUTPUTS_DIR");
    if (dir == nullptr) return;
    juce::FileOutputStream out(juce::File(dir).getChildFile(name + ".png"));
    EXPECT_TRUE(juce::PNGImageFormat().writeImageToStream(Picture(*editor, 2.0f), out));
  }

  Scene& scene = Find<Scene>("scene");
};

TEST_F(SceneTest, TheSliceBrownsAsTheSoundIsPushedHarder) {
  Set("drive", 0.0f);
  Play(5, -20.0f);
  EXPECT_LT(scene.Burnt(), 0.1f);
  float burnt = scene.Burnt(), bright = Crumb().getPerceivedBrightness();
  for (float drive : {12.0f, 24.0f, 36.0f}) {
    Set("drive", drive);
    EXPECT_GT(scene.Burnt(), burnt + 0.1f) << drive;
    EXPECT_LT(Crumb().getPerceivedBrightness(), bright - 0.05f) << drive;
    burnt = scene.Burnt();
    bright = Crumb().getPerceivedBrightness();
  }
  Play(5, 0.0f);
  EXPECT_EQ(scene.Burnt(), 1.0f);
  Play(150, -150.0f);
  EXPECT_EQ(scene.Burnt(), 0.0f) << "Silence toasts nothing";
}

TEST_F(SceneTest, TheCurveIsTheShapes) {
  Set("drive", 0.0f);
  const auto rise = [&] { return scene.OnCurve(0.0f).y - scene.OnCurve(1.0f).y; };
  const float tape = rise();
  dynamic_cast<juce::AudioParameterChoice&>(Parameter("shape")) = 2;
  EXPECT_NEAR(rise() / tape, std::sqrt(2.0f), 0.01f);
  Set("drive", 20.0f);
  EXPECT_NEAR(scene.OnCurve(0.5f).y, scene.OnCurve(1.0f).y, 0.01f) << "Cut off";
}

TEST_F(SceneTest, TheCurveStaysOnTheSlice) {
  for (int shape = 0; shape < 4; ++shape)
    for (float drive : {0.0f, 12.0f, 36.0f}) {
      dynamic_cast<juce::AudioParameterChoice&>(Parameter("shape")) = shape;
      Set("drive", drive);
      Play(2, 0.0f);
      for (float in = -1.0f; in <= 1.0f; in += 0.01f)
        ASSERT_TRUE(SlicePath(scene.Slice()).contains(scene.OnCurve(in)))
            << shape << " " << drive << " " << in;
    }
}

TEST_F(SceneTest, TheHeavyPartIsAsFarAsTheSoundGoes) {
  Play(5, -6.0f);
  EXPECT_NEAR(scene.Reach(), 0.5f, 0.01f);
  Play(1, -30.0f);
  EXPECT_LT(scene.Reach(), 0.5f);
  EXPECT_GT(scene.Reach(), 0.4f) << "It falls slowly";
  Play(100, -150.0f);
  EXPECT_LT(scene.Reach(), 0.01f);
}

TEST_F(SceneTest, TheWavesAreOfAToneAsLoudAsTheSound) {
  Set("drive", 0.0f);
  const float middle = scene.Waves().getCentreY();
  const auto height = [&](juce::Point<float> at) { return middle - at.y; };
  // Quiet, it comes out as it went in.
  Play(100, -40.0f);
  EXPECT_NEAR(height(scene.ComesOut(0.125f)) / height(scene.GoesIn(0.125f)), 1.0f, 0.05f);
  EXPECT_GT(height(scene.GoesIn(0.125f)), 0.25f * scene.Waves().getHeight())
      << "Drawn as large at any level";
  // Loud, it is flattened, and half of that with half of it mixed in.
  Set("drive", 24.0f);
  Play(5, 0.0f);
  const float in = height(scene.GoesIn(0.04f)), out = height(scene.ComesOut(0.04f));
  const float peak_in = height(scene.GoesIn(0.125f)), peak = height(scene.ComesOut(0.125f));
  EXPECT_GT(out / peak, 1.5f * in / peak_in);
  Set("mix", 0.5f);
  EXPECT_NEAR(height(scene.ComesOut(0.125f)), (peak + peak_in) / 2.0f, 0.5f);
  Set("mix", 0.0f);
  EXPECT_NEAR(height(scene.ComesOut(0.04f)), in, 0.01f);
}

TEST_F(SceneTest, WithNothingPlayingTheWaveIsAtMinus12) {
  Set("drive", 24.0f);
  const auto fresh = scene.ComesOut(0.04f);
  // Falling from here, it comes within a rounding error of the bottom before it gets there.
  Play(5, 0.0f);
  EXPECT_GT(fresh.getDistanceFrom(scene.ComesOut(0.04f)), 5.0f);
  Play(100, -150.0f);
  EXPECT_EQ(scene.ComesOut(0.04f), fresh);
  Play(5, -12.0f);
  EXPECT_NEAR(scene.ComesOut(0.04f).y, fresh.y, 0.5f);
}

TEST_F(SceneTest, TheWavesAreWithoutToneAndOutput) {
  Play(5, 0.0f);
  const auto before = scene.ComesOut(0.04f);
  Set("tone", 1000.0f);
  Set("output", -12.0f);
  EXPECT_EQ(scene.ComesOut(0.04f), before);
}

TEST_F(SceneTest, BypassedNothingIsToastedOrBent) {
  Set("drive", 36.0f);
  Play(5, 0.0f, true);
  EXPECT_EQ(scene.Burnt(), 0.0f);
  EXPECT_EQ(scene.ComesOut(0.04f), scene.GoesIn(0.04f));
  const auto before = Picture(scene);
  Play(1, 0.0f);
  EXPECT_EQ(scene.Burnt(), 1.0f);
  EXPECT_NE(scene.ComesOut(0.04f), scene.GoesIn(0.04f));
  EXPECT_FALSE(Same(before, Picture(scene)));
}

TEST_F(SceneTest, TheWavesStayInTheirPane) {
  for (int shape = 0; shape < 4; ++shape)
    for (float drive : {0.0f, 12.0f, 24.0f, 36.0f})
      for (float level : {0.0f, -12.0f, -30.0f, -150.0f}) {
        dynamic_cast<juce::AudioParameterChoice&>(Parameter("shape")) = shape;
        Set("drive", drive);
        Play(80, level);
        for (float along = 0.0f; along < 1.0f; along += 0.01f)
          ASSERT_TRUE(scene.Waves().contains(scene.ComesOut(along)))
              << shape << " " << drive << " " << level;
      }
}

TEST_F(SceneTest, TheKeyHasRoomForItsWords) {
  float right = 0.0f;
  for (const auto& key : scene.Keys()) {
    EXPECT_LE(juce::GlyphArrangement::getStringWidth(audio::look::Type(), key.words),
              key.area.getWidth())
        << key.words;
    EXPECT_GE(key.area.getX(), right) << key.words;
    right = key.area.getRight();
  }
  EXPECT_LE(right, scene.Waves().getRight());
}

TEST_F(SceneTest, DraggingTheLeverMovesTheDriveWithTheMouse) {
  Set("drive", 12.0f);
  const auto at = scene.Lever().getCentre();
  Drag(at, -40.0f);
  EXPECT_GT(Value("drive"), 12.0f) << "Down is more";
  EXPECT_NEAR(scene.Lever().getCentreY(), at.y + 40.0f, 0.5f);
  Drag(scene.Lever().getCentre(), -1000.0f);
  EXPECT_EQ(Value("drive"), 36.0f);
  Drag(scene.Lever().getCentre(), 1000.0f);
  EXPECT_EQ(Value("drive"), 0.0f);
  AsMouse().mouseDoubleClick(Mouse(scene, scene.Lever().getCentre()));
  EXPECT_NEAR(Value("drive"), 12.0f, 0.01f);
}

TEST_F(SceneTest, TheHintSaysWhatTheMouseIsOver) {
  auto& hint = Find<juce::Label>("hint");
  const auto invitation = hint.getText();
  AsMouse().mouseMove(Mouse(scene, scene.Lever().getCentre()));
  EXPECT_TRUE(hint.getText().startsWith("Drive 12.0 dB")) << hint.getText();
  AsMouse().mouseExit(Mouse(scene, {}));
  EXPECT_EQ(hint.getText(), invitation);
  EXPECT_FALSE(AsMouse().hitTest(4, 4));
}

TEST_F(SceneTest, WhateverChangesTheCurveOrTheWavesRedrawsThem) {
  Play(5, 0.0f);
  for (const char* id : {"drive", "shape", "mix"}) {
    const auto before = Picture(scene);
    const auto repaints = std::make_shared<audio::testing::RepaintRecorder::Areas>();
    scene.setCachedComponentImage(
        new audio::testing::RepaintRecorder(scene.getLocalBounds(), repaints));
    repaints->clear();
    Parameter(id).setValueNotifyingHost(0.6f);
    EXPECT_FALSE(repaints->isEmpty()) << id;
    scene.setCachedComponentImage(nullptr);
    EXPECT_FALSE(Same(before, Picture(scene))) << id;
  }
}

TEST_F(SceneTest, ASteadySoundRedrawsNothing) {
  Play(5, -10.0f);
  const auto repaints = std::make_shared<audio::testing::RepaintRecorder::Areas>();
  scene.setCachedComponentImage(
      new audio::testing::RepaintRecorder(scene.getLocalBounds(), repaints));
  repaints->clear();
  Play(5, -10.0f);
  EXPECT_TRUE(repaints->isEmpty());
  Play(1, -5.0f);
  EXPECT_FALSE(repaints->isEmpty());
  scene.setCachedComponentImage(nullptr);
}

// A host's block can last longer than a frame.
TEST_F(SceneTest, AFrameWithNoBlockIsNotSilence) {
  Play(5, -6.0f);
  for (int i = 0; i < 6; ++i) scene.timerCallback();
  EXPECT_NEAR(scene.Reach(), 0.5f, 0.01f);
  for (int i = 0; i < 100; ++i) scene.timerCallback();
  EXPECT_LT(scene.Reach(), 0.01f) << "Once the host has stopped";
}

// To see it on bread, on charcoal and between.
TEST_F(SceneTest, TheCurveShowsHoweverBurntTheSlice) {
  for (float drive : {0.0f, 12.0f, 24.0f, 36.0f}) {
    Set("drive", drive);
    Play(5, 0.0f);
    const auto slice = Picture(scene).getClippedImage(scene.Slice().toNearestInt());
    EXPECT_GT(Pixels(slice, kEnamel), 150) << drive;
    EXPECT_GT(Pixels(slice, juce::Colours::white), 100) << drive << ", either side of it";
  }
}

TEST_F(SceneTest, ItsMarkIsASliceWithACurveCutOut) {
  const auto mark = Picture(Find("brand"), 2.0f).getClippedImage(audio::Brand::Mark() * 2);
  const auto ink = [&](float x, float y) {
    return mark.getPixelAt(juce::roundToInt(x * static_cast<float>(mark.getWidth())),
                           juce::roundToInt(y * static_cast<float>(mark.getHeight())));
  };
  EXPECT_EQ(ink(0.3f, 0.45f), Theme().ink);
  EXPECT_EQ(ink(0.7f, 0.75f), Theme().ink);
  EXPECT_EQ(ink(0.5f, 0.57f).getAlpha(), 0) << "The curve";
}

TEST(MeterTest, KeepsTheMostUntilItIsTaken) {
  Meter meter;
  EXPECT_FALSE(meter.Take().has_value());
  meter.Add(0.2f, false);
  meter.Add(0.5f, false);
  meter.Add(0.1f, false);
  EXPECT_EQ(meter.Take(), 0.5f);
  EXPECT_FALSE(meter.Take().has_value());
  meter.Add(0.0f, false);
  EXPECT_EQ(meter.Take(), 0.0f) << "Silence is something";
  EXPECT_FALSE(meter.bypassed());
  meter.Add(0.0f, true);
  EXPECT_TRUE(meter.bypassed());
}

// For the README, and for looking at.
TEST_F(SceneTest, Pictures) {
  Save("initial");
  Play(5, -8.0f);
  Save("tape");
  dynamic_cast<juce::AudioParameterChoice&>(Parameter("shape")) = 1;
  Set("drive", 16.0f);
  Save("working");
  dynamic_cast<juce::AudioParameterChoice&>(Parameter("shape")) = 3;
  Set("drive", 30.0f);
  Save("folded");
  dynamic_cast<juce::AudioParameterChoice&>(Parameter("shape")) = 2;
  Set("drive", 36.0f);
  Play(5, 0.0f);
  Save("burnt");
}

}  // namespace
}  // namespace toasty
