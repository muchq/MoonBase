#include "domains/media/libs/audio/testing/editor_test.h"

#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <vector>

#include "domains/media/apps/belfry/scene.h"
#include "domains/media/libs/audio/ui/brand.h"
#include "domains/media/libs/audio/ui/editor.h"

namespace belfry {
namespace {

constexpr int kRate = 48000;

class SceneTest : public audio::testing::EditorTest {
 protected:
  SceneTest() { plugin->prepareToPlay(kRate, 1600); }

  void Set(const juce::String& id, float value) {
    auto& parameter = Parameter(id);
    parameter.setValueNotifyingHost(parameter.convertTo0to1(value));
  }

  // As many frames of the picture, of a steady level.
  void Play(int frames, float level, bool bypassed = false) {
    juce::AudioBuffer<float> audio(2, 32);  // Only its peak is drawn.
    juce::MidiBuffer midi;
    for (int f = 0; f < frames; ++f) {
      for (int c = 0; c < 2; ++c)
        juce::FloatVectorOperations::fill(audio.getWritePointer(c), level, audio.getNumSamples());
      bypassed ? plugin->processBlockBypassed(audio, midi) : plugin->processBlock(audio, midi);
      scene.timerCallback();
    }
  }

  // Presses the left button at `from`, moves by that much and lets go.
  void Drag(juce::Point<float> from, juce::Point<float> by) {
    const auto to = from + by;
    const auto now = juce::Time::getCurrentTime();
    const juce::MouseEvent moved(juce::Desktop::getInstance().getMainMouseSource(), to,
                                 juce::ModifierKeys::leftButtonModifier, 0.0f, 0.0f, 0.0f, 0.0f,
                                 0.0f, &scene, &scene, now, from, now, 1, true);
    AsMouse().mouseDown(Mouse(scene, from));
    AsMouse().mouseDrag(moved);
    AsMouse().mouseUp(moved);
  }
  juce::Component& AsMouse() { return scene; }
  juce::Point<float> Moon() const { return scene.Moon().getCentre(); }
  juce::Point<float> Bell() const { return scene.Bell().getCentre(); }

  int Count(auto which) const {
    const auto flock = scene.Flock();
    return static_cast<int>(std::ranges::count_if(flock, which));
  }
  // The latest that any of them is.
  float Last(bool high) const {
    float last = 0.0f;
    for (const auto& bat : scene.Flock())
      if (bat.high == high) last = std::max(last, bat.seconds);
    return last;
  }
  // The most awake of those in a stretch of time.
  float Awake(float from, float to) const {
    float most = 0.0f;
    for (const auto& bat : scene.Flock())
      if (bat.seconds >= from && bat.seconds < to) most = std::max(most, scene.Awake(bat));
    return most;
  }

  // What the scene asks to repaint from now on.
  std::shared_ptr<audio::testing::RepaintRecorder::Areas> Watch() {
    const auto repaints = std::make_shared<audio::testing::RepaintRecorder::Areas>();
    scene.setCachedComponentImage(
        new audio::testing::RepaintRecorder(scene.getLocalBounds(), repaints));
    repaints->clear();  // Being given one repaints it.
    return repaints;
  }

  void Save(const juce::String& name) {
    const char* const dir = std::getenv("TEST_UNDECLARED_OUTPUTS_DIR");
    if (dir == nullptr) return;
    juce::FileOutputStream out(juce::File(dir).getChildFile(name + ".png"));
    EXPECT_TRUE(juce::PNGImageFormat().writeImageToStream(Picture(*editor, 2.0f), out));
  }

  Scene& scene = Find<Scene>("scene");
};

TEST_F(SceneTest, BatsFillTheTailAndGetSmallerAsItFades) {
  Set("damping", 0.0f);
  Set("pre_delay", 0.1f);
  Set("decay", 4.0f);
  const auto flock = scene.Flock();
  ASSERT_GT(flock.size(), 80u);
  float last = 1e9f;
  for (const auto& bat : flock) {
    EXPECT_GE(bat.seconds, 0.1f);
    EXPECT_LE(bat.seconds, 4.1f);
    EXPECT_NEAR(bat.at.x, scene.Across(bat.seconds), 0.1f);
    EXPECT_NEAR(bat.level, std::pow(10.0f, -3.0f * (bat.seconds - 0.1f) / 4.0f), 1e-3f);
    if (bat.high) continue;
    EXPECT_LE(bat.size, last);
    last = bat.size;
  }
  EXPECT_GT(Last(false), 3.7f);
}

TEST_F(SceneTest, TheMoonIsWhereTheTailIsSixtyDown) {
  Set("decay", 4.0f);
  Set("pre_delay", 0.2f);
  EXPECT_NEAR(Moon().x, scene.Across(4.2f), 0.1f);
}

TEST_F(SceneTest, DampingKeepsTheSmallBatsFromGettingFar) {
  Set("decay", 4.0f);
  Set("damping", 0.0f);
  EXPECT_GT(Last(true), 3.5f);
  Set("damping", 1.0f);
  EXPECT_LE(Last(true), 0.4f);
  EXPECT_GT(Last(true), 0.0f);
  EXPECT_GT(Last(false), 3.5f);
}

TEST_F(SceneTest, BatsTakeOff) {
  const auto flies = [](const auto& bat) { return bat.flies; };
  EXPECT_EQ(Count(flies), 0);
  Set("bats", 0.5f);
  const int half = Count(flies);
  EXPECT_NEAR(half, 0.5 * static_cast<double>(scene.Flock().size()), 15);
  Set("bats", 1.0f);
  EXPECT_EQ(Count(flies), static_cast<int>(scene.Flock().size()));
  // The later, the higher.
  const auto flock = scene.Flock();
  EXPECT_LT(flock.back().at.y, 40.0f);
}

TEST_F(SceneTest, EverythingIsInTheWindowWhateverTheSettings) {
  const auto window = scene.getLocalBounds().toFloat();
  for (float size : {3.0f, 40.0f})
    for (float decay : {0.3f, 30.0f})
      for (float rest : {0.0f, 1.0f}) {
        Set("size", size);
        Set("decay", decay);
        for (const char* id : {"pre_delay", "flutter", "bats", "width"})
          Parameter(id).setValueNotifyingHost(rest);
        EXPECT_TRUE(window.contains(scene.Bell())) << size;
        EXPECT_TRUE(window.contains(scene.Moon())) << decay;
        EXPECT_FALSE(scene.Bell().intersects(scene.Moon())) << size << " " << decay;
        for (const auto& bat : scene.Flock()) EXPECT_TRUE(window.contains(bat.at)) << decay;
      }
}

TEST_F(SceneTest, DraggingTheMoonSetsTheDecayWithTheMouse) {
  Set("pre_delay", 0.1f);
  Set("decay", 2.0f);
  Drag(Moon(), {scene.Across(8.1f) - scene.Across(2.1f), 30.0f});
  EXPECT_NEAR(Value("decay"), 8.0f, 0.05f);
  Drag(Moon(), {2000.0f, 0.0f});
  EXPECT_NEAR(Value("decay"), 30.0f, 0.01f);
  Drag(Moon(), {-2000.0f, 0.0f});
  EXPECT_NEAR(Value("decay"), 0.3f, 1e-3f);
}

TEST_F(SceneTest, PullingTheBellDownMakesTheTowerLarger) {
  const float before = scene.Bell().getBottom();
  Drag(Bell(), {10.0f, 20.0f});
  EXPECT_NEAR(scene.Bell().getBottom(), before + 20.0f, 0.5f);
  EXPECT_GT(Value("size"), 14.0f);
  Drag(Bell(), {0.0f, 1000.0f});
  EXPECT_NEAR(Value("size"), 40.0f, 0.01f);
  Drag(Bell(), {0.0f, -1000.0f});
  EXPECT_NEAR(Value("size"), 3.0f, 0.01f);
}

TEST_F(SceneTest, ADoubleClickPutsItBack) {
  Set("size", 30.0f);
  Set("decay", 9.0f);
  AsMouse().mouseDoubleClick(Mouse(scene, Bell()));
  AsMouse().mouseDoubleClick(Mouse(scene, Moon()));
  EXPECT_NEAR(Value("size"), 12.0f, 1e-3f);
  EXPECT_NEAR(Value("decay"), 2.5f, 1e-3f);
}

TEST_F(SceneTest, TheHintSaysWhatTheMouseIsOverAndWhichWayItGoes) {
  auto& hint = Find<juce::Label>("hint");
  const auto invitation = hint.getText();
  AsMouse().mouseMove(Mouse(scene, Bell()));
  EXPECT_TRUE(hint.getText().startsWith("Size 12 m")) << hint.getText();
  EXPECT_EQ(scene.getMouseCursor(), juce::MouseCursor::UpDownResizeCursor);
  AsMouse().mouseMove(Mouse(scene, Moon()));
  EXPECT_TRUE(hint.getText().startsWith("Decay 2.50 s")) << hint.getText();
  EXPECT_EQ(scene.getMouseCursor(), juce::MouseCursor::LeftRightResizeCursor);
  AsMouse().mouseExit(Mouse(scene, {}));
  EXPECT_EQ(hint.getText(), invitation);
  EXPECT_FALSE(AsMouse().hitTest(scene.getWidth() - 4, scene.getHeight() - 4));
}

TEST_F(SceneTest, BatsWakeAsTheSoundGetsToThem) {
  Set("damping", 0.0f);
  Set("decay", 5.0f);
  Play(1, 0.0f);
  EXPECT_EQ(Awake(0.0f, 5.0f), 0.0f);
  Play(1, 0.9f);
  Play(30, 0.0f);
  EXPECT_GT(Awake(0.9f, 1.1f), 0.6f);
  EXPECT_EQ(Awake(1.3f, 5.0f), 0.0f) << "Not there yet";
  EXPECT_EQ(Awake(0.0f, 0.7f), 0.0f) << "Gone by";
  Play(180, 0.0f);
  EXPECT_EQ(Awake(0.0f, 5.0f), 0.0f);
  Play(30, 0.9f, true);
  EXPECT_EQ(Awake(0.0f, 5.0f), 0.0f) << "Bypassed, there is no tail";
  Play(1, 0.0f);
  EXPECT_GT(Awake(0.0f, 0.5f), 0.5f) << "But it went on, and is still there after";
}

// A host's block can last longer than a frame.
TEST_F(SceneTest, AFrameWithNoBlockIsNotSilence) {
  Play(1, 0.9f);
  for (int i = 0; i < 6; ++i) scene.timerCallback();
  EXPECT_GT(Awake(0.0f, 0.05f), 0.6f);
  for (int i = 0; i < 20; ++i) scene.timerCallback();
  EXPECT_EQ(Awake(0.0f, 0.05f), 0.0f) << "Once the host has stopped";
}

TEST_F(SceneTest, TheBellSwingsWithTheSoundAndComesToRest) {
  const auto bell = [&] {
    return Picture(scene).getClippedImage(scene.Bell().toNearestInt()).createCopy();
  };
  const auto rest = bell();
  Play(8, 0.9f);
  EXPECT_FALSE(Same(bell(), rest));
  Play(30 * 32, 0.0f);
  EXPECT_TRUE(Same(bell(), rest));
  // And then there is nothing to draw.
  const auto repaints = Watch();
  Play(3, 0.0f);
  EXPECT_TRUE(repaints->isEmpty());
  scene.setCachedComponentImage(nullptr);
}

TEST_F(SceneTest, ABellSwingsInsideTheWindowAndNeverJumps) {
  const auto window = scene.getLocalBounds().toFloat();
  for (float size : {3.0f, 20.0f, 40.0f}) {
    Set("size", size);
    const auto rest = scene.Bell();
    float widest = 0.0f;
    for (int rest_for = 0; rest_for < 40; rest_for += 5) {  // Struck again anywhere in a swing.
      Play(rest_for, 0.0f);
      float last = scene.Swing();
      for (int i = 0; i < 40; ++i) {
        Play(1, i < 30 ? 1.0f : 0.0f);
        EXPECT_LT(std::abs(scene.Swing() - last), 0.1f) << size << " m";
        last = scene.Swing();
        widest = std::max(widest, std::abs(last));
        juce::Path rim;
        rim.addRectangle(rest);
        rim.applyTransform(juce::AffineTransform::rotation(last, rest.getCentreX(), rest.getY()));
        EXPECT_GE(rim.getBounds().getX(), window.getX()) << size << " m";
      }
    }
    EXPECT_GT(widest, 0.05f) << size << " m";
  }
  Play(10, 1.0f, true);
  Play(100, 1.0f, true);
  EXPECT_EQ(scene.Swing(), 0.0f) << "Bypassed, it comes to rest";
}

TEST_F(SceneTest, OnceTheTailIsGoneThereIsNothingToDraw) {
  Set("decay", 0.3f);
  Play(1, 0.9f);
  // The bell takes the longest, at three seconds.
  Play(100, 0.0f);
  auto repaints = Watch();
  Play(3, 0.0f);
  Play(3, 1e-6f);
  EXPECT_TRUE(repaints->isEmpty()) << "Nor for what nobody can hear";
  Play(1, 0.5f);
  EXPECT_FALSE(repaints->isEmpty());
  scene.setCachedComponentImage(nullptr);
  // A sound from before is where it would be by now.
  Play(59, 0.0f);
  Set("decay", 10.0f);
  EXPECT_GT(Awake(1.8f, 2.2f), 0.3f);
  EXPECT_EQ(Awake(0.0f, 1.5f), 0.0f);
}

TEST_F(SceneTest, EveryControlOfThePictureRedrawsIt) {
  Set("bats", 0.3f);
  for (const char* id : {"size", "decay", "pre_delay", "damping", "flutter", "bats", "width"}) {
    const auto before = Picture(scene);
    const auto repaints = Watch();
    Parameter(id).setValueNotifyingHost(Parameter(id).getValue() > 0.7f ? 0.0f : 0.9f);
    EXPECT_FALSE(repaints->isEmpty()) << id;
    scene.setCachedComponentImage(nullptr);
    EXPECT_FALSE(Same(before, Picture(scene))) << id;
  }
}

TEST_F(SceneTest, ItSaysHowLargeAndHowLong) {
  EXPECT_EQ(scene.Tower(), "A tower 12 m across");
  EXPECT_EQ(scene.Fades(), "2.50 s to the moon");
}

TEST_F(SceneTest, ItsMarkIsABat) {
  const auto mark = Picture(Find("brand"), 2.0f).getClippedImage(audio::Brand::Mark() * 2);
  EXPECT_EQ(Pieces(mark.createCopy()), 1);
}

TEST(MeterTest, KeepsTheMostUntilItIsTaken) {
  Meter meter;
  EXPECT_FALSE(meter.Take().has_value());
  meter.Add(0.5f, false);
  meter.Add(0.2f, false);
  EXPECT_EQ(meter.Take(), 0.5f);
  EXPECT_FALSE(meter.Take().has_value());
  meter.Add(0.0f, false);
  EXPECT_EQ(meter.Take(), 0.0f) << "Silence is something";
}

// For the README, and for looking at.
TEST_F(SceneTest, Pictures) {
  Save("initial");
  const auto hits = [&](int apart, int times) {
    for (int i = 0; i < times; ++i)
      for (int f = 0; f < apart; ++f) Play(1, 0.9f * std::pow(0.7f, static_cast<float>(f)));
  };
  Set("size", 20.0f);
  Set("decay", 5.0f);
  hits(12, 12);
  Save("working");
  Set("size", 36.0f);
  Set("decay", 16.0f);
  Set("damping", 0.1f);
  Set("flutter", 0.5f);
  Set("bats", 0.7f);
  hits(12, 34);
  Save("bats");
}

}  // namespace
}  // namespace belfry
