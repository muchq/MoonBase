#include "domains/media/libs/audio/testing/editor_test.h"

#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdlib>
#include <numbers>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "domains/media/apps/panini/scene.h"
#include "domains/media/libs/audio/ui/brand.h"
#include "domains/media/libs/audio/ui/editor.h"

namespace panini {
namespace {

constexpr int kRate = 48000;

struct Recorder final : juce::AudioProcessorParameter::Listener {
  void parameterValueChanged(int, float) override { log += 'v'; }
  void parameterGestureChanged(int, bool starting) override { log += starting ? '(' : ')'; }
  std::string log;
};

class SceneTest : public audio::testing::EditorTest {
 protected:
  SceneTest() { plugin->prepareToPlay(kRate, 1600); }

  void Set(const juce::String& id, float value) {
    auto& parameter = Parameter(id);
    parameter.setValueNotifyingHost(parameter.convertTo0to1(value));
  }
  void Play(std::vector<float>& sound) {
    juce::MidiBuffer midi;
    for (size_t at = 0; at < sound.size(); at += 1600) {
      const auto size = std::min<size_t>(1600, sound.size() - at);
      juce::AudioBuffer<float> audio(2, static_cast<int>(size));
      for (int c = 0; c < 2; ++c) audio.copyFrom(c, 0, sound.data() + at, static_cast<int>(size));
      plugin->processBlock(audio, midi);
      std::copy_n(audio.getReadPointer(0), size, sound.data() + at);
      scene.timerCallback();
    }
  }
  std::vector<float> Tone(float hz, float level, float seconds) const {
    std::vector<float> sound(static_cast<size_t>(seconds * kRate));
    for (size_t i = 0; i < sound.size(); ++i)
      sound[i] = level * static_cast<float>(std::sin(2.0 * std::numbers::pi * hz *
                                                     static_cast<double>(i) / kRate));
    return sound;
  }

  juce::Point<float> Food(size_t band) const {
    return scene.Foot(band).translated(0.0f, -Scene::kFood / 2.0f);
  }
  juce::MouseEvent Moved(juce::Point<float> from, juce::Point<float> by) {
    const auto now = juce::Time::getCurrentTime();
    return {juce::Desktop::getInstance().getMainMouseSource(),
            from + by,
            juce::ModifierKeys::leftButtonModifier,
            0.0f,
            0.0f,
            0.0f,
            0.0f,
            0.0f,
            &scene,
            &scene,
            now,
            from,
            now,
            1,
            true};
  }
  void Drag(juce::Point<float> from, juce::Point<float> by) {
    AsMouse().mouseDown(Mouse(scene, from));
    AsMouse().mouseDrag(Moved(from, by));
    AsMouse().mouseUp(Moved(from, by));
  }
  void Scroll(juce::Point<float> at, float up) {
    AsMouse().mouseWheelMove(Mouse(scene, at), {0.0f, up, false, true, false});
  }
  juce::Component& AsMouse() { return scene; }
  // That far down the picture.
  float Down(float db) const { return scene.Y(-db) - scene.Y(0.0f); }

  void Save(const juce::String& name) {
    const char* const dir = std::getenv("TEST_UNDECLARED_OUTPUTS_DIR");
    if (dir == nullptr) return;
    juce::FileOutputStream out(juce::File(dir).getChildFile(name + ".png"));
    EXPECT_TRUE(juce::PNGImageFormat().writeImageToStream(Picture(*editor, 2.0f), out));
  }

  Scene& scene = Find<Scene>("scene");
};

// What comes out after a click, beside where the cheese is drawn.
TEST_F(SceneTest, TheCheeseIsWhatTheFiltersDo) {
  for (float rate : {44100.0f, 48000.0f, 96000.0f}) {
    plugin->prepareToPlay(rate, 1600);
    plugin->setRateAndBufferSizeDetails(rate, 1600);
    for (const auto& [low, high] : {std::pair{0.0f, 1.0f}, {1.0f, 0.0f}, {3.0f, 4.0f}}) {
      Set("low_shape", low);
      Set("low_freq", 90.0f);
      Set("low_gain", 9.0f);
      Set("low_mid_gain", -7.0f);
      Set("high_mid_gain", 12.0f);
      Set("high_mid_width", 0.3f);
      Set("high_shape", high);
      Set("high_freq", 14000.0f);
      Set("high_gain", -12.0f);
      plugin->reset();
      std::vector<float> click(static_cast<size_t>(rate));
      click[0] = 1.0f;
      Play(click);
      for (float hz : {30.0f, 90.0f, 400.0f, 1500.0f, 2500.0f, 9000.0f, 14000.0f, 19000.0f}) {
        std::complex<double> sum = 0.0;
        for (size_t i = 0; i < click.size(); ++i)
          sum += static_cast<double>(click[i]) *
                 std::polar(1.0, -2.0 * std::numbers::pi * hz * static_cast<double>(i) / rate);
        const auto db = static_cast<float>(20.0 * std::log10(std::abs(sum)));
        if (db > -60.0f) EXPECT_NEAR(scene.CheeseDb(hz), db, 0.05f) << hz << " at " << rate;
      }
    }
  }
}

TEST_F(SceneTest, TheFoodSitsOnTheCheese) {
  Set("low_mid_gain", 6.0f);
  Set("high_mid_gain", -9.0f);
  Set("high_gain", 5.0f);
  for (size_t i = 0; i < kBands.size(); ++i) {
    const float hz = Value(kBands[i].freq);
    EXPECT_NEAR(scene.Foot(i).x, scene.X(hz), 0.01f);
    EXPECT_NEAR(scene.Foot(i).y, scene.Y(scene.CheeseDb(hz)), 0.01f);
    EXPECT_NEAR(scene.Hz(scene.X(hz)), hz, 0.01f * hz);
  }
  // And stay in the picture, wherever it goes.
  for (const auto& ids : kBands) {
    Set(ids.freq, 20000.0f);
    Set(ids.gain, 18.0f);
  }
  EXPECT_GE(scene.Foot(1).y, Scene::kFood);
  EXPECT_LE(scene.Foot(1).x, static_cast<float>(scene.getWidth()));
  for (const auto& ids : kBands) {
    Set(ids.freq, 20.0f);
    Set(ids.gain, -18.0f);
  }
  EXPECT_LE(scene.Foot(1).y, static_cast<float>(scene.getHeight()));
  EXPECT_GE(scene.Foot(1).x, 0.0f);
}

TEST_F(SceneTest, EachGoesWithTheMouse) {
  for (size_t i = 0; i < kBands.size(); ++i) {
    const auto& ids = kBands[i];
    const float hz = Value(ids.freq);
    const juce::Point<float> by(scene.X(1.5f * hz) - scene.X(hz), Down(5.0f));
    const auto feet = scene.Foot(i);
    Drag(Food(i), by);
    EXPECT_NEAR(Value(ids.freq), 1.5f * hz, 0.02f * hz) << ids.name;
    // A shelf has only half its gain there.
    EXPECT_NEAR(Value(ids.gain), ids.shape == nullptr ? -5.0f : -10.0f, 0.1f) << ids.name;
    EXPECT_LT(scene.Foot(i).getDistanceFrom(feet + by), 6.0f) << ids.name;
    Drag(Food(i), {-3000.0f, -3000.0f});
    EXPECT_EQ(Value(ids.freq), 20.0f);
    EXPECT_EQ(Value(ids.gain), 18.0f);
    Set(ids.freq, hz);
    Set(ids.gain, 0.0f);
  }
}

TEST_F(SceneTest, DraggingACutBendsItsCorner) {
  Set("low_shape", 3.0f);
  const float up = scene.CheeseDb(100.0f);
  Drag(Food(0), {0.0f, -Down(9.0f)});
  EXPECT_NEAR(scene.CheeseDb(100.0f), up + 9.0f, 0.2f);
  EXPECT_EQ(Value("low_gain"), 0.0f);
  Drag(Food(0), {0.0f, 3000.0f});
  EXPECT_EQ(Value("low_width"), 4.0f);
}

TEST_F(SceneTest, ScrollingWidensItsBand) {
  Scroll(Food(1), 0.5f);
  EXPECT_NEAR(Value("low_mid_width"), std::numbers::sqrt2_v<float>, 0.01f);
  Scroll(Food(1), -0.5f);
  Scroll(Food(1), -0.5f);
  EXPECT_NEAR(Value("low_mid_width"), 1.0f / std::numbers::sqrt2_v<float>, 0.01f);
  for (int i = 0; i < 20; ++i) Scroll(Food(1), -1.0f);
  EXPECT_NEAR(Value("low_mid_width"), 0.1f, 1e-4f);
  Scroll({scene.X(1000.0f), scene.Y(-20.0f)}, 1.0f);  // On nothing.
  EXPECT_EQ(Value("high_mid_width"), 1.0f);
}

TEST_F(SceneTest, ADoubleClickPutsItBack) {
  Set("high_mid_freq", 3000.0f);
  Set("high_mid_gain", 9.0f);
  Set("high_mid_width", 3.0f);
  Set("low_gain", 3.0f);
  AsMouse().mouseDoubleClick(Mouse(scene, Food(2)));
  EXPECT_NEAR(Value("high_mid_freq"), 2500.0f, 1.0f);
  EXPECT_NEAR(Value("high_mid_gain"), 0.0f, 1e-4f);
  EXPECT_NEAR(Value("high_mid_width"), 1.0f, 1e-3f);
  EXPECT_NEAR(Value("low_gain"), 3.0f, 1e-4f);
}

TEST_F(SceneTest, ADragIsOneGestureOfWhatItMoves) {
  const auto seen = [&](const char* id) {
    Recorder recorder;
    Parameter(id).addListener(&recorder);
    Drag(Food(0), {20.0f, 20.0f});
    Parameter(id).removeListener(&recorder);
    return recorder.log;
  };
  EXPECT_EQ(seen("low_freq"), "(v)");
  EXPECT_EQ(seen("low_gain"), "(v)");
  EXPECT_EQ(seen("low_width"), "");
  Set("low_shape", 2.0f);
  EXPECT_EQ(seen("low_gain"), "");
  EXPECT_EQ(seen("low_width"), "(v)");
}

TEST_F(SceneTest, ASecondFingerOrAHostLeavesADragWhole) {
  Recorder first, second;
  Parameter("low_mid_gain").addListener(&first);
  Parameter("high_mid_gain").addListener(&second);
  const auto food = Food(1);
  AsMouse().mouseDown(Mouse(scene, food));
  AsMouse().mouseDown(Mouse(scene, Food(2)));
  AsMouse().mouseDown(Mouse(scene, {1.0f, 1.0f}));  // On nothing.
  AsMouse().mouseMove(Mouse(scene, Food(2)));
  AsMouse().mouseExit(Mouse(scene, {}));
  Scroll(Food(2), 1.0f);
  AsMouse().mouseUp(Mouse(scene, food));
  Parameter("low_mid_gain").removeListener(&first);
  Parameter("high_mid_gain").removeListener(&second);
  EXPECT_EQ(first.log, "()");
  EXPECT_EQ(second.log, "");
  EXPECT_EQ(Value("high_mid_width"), 1.0f);
  // Automation can make it a cut in the middle of a drag.
  Recorder gain, width;
  Parameter("low_gain").addListener(&gain);
  Parameter("low_width").addListener(&width);
  AsMouse().mouseDown(Mouse(scene, Food(0)));
  Set("low_shape", 2.0f);
  AsMouse().mouseUp(Mouse(scene, Food(0)));
  Parameter("low_gain").removeListener(&gain);
  Parameter("low_width").removeListener(&width);
  EXPECT_EQ(gain.log, "()");
  EXPECT_EQ(width.log, "");
}

TEST_F(SceneTest, ClosingTheWindowEndsADrag) {
  Recorder recorder;
  Parameter("high_freq").addListener(&recorder);
  AsMouse().mouseDown(Mouse(scene, Food(3)));
  Close();
  Parameter("high_freq").removeListener(&recorder);
  EXPECT_EQ(recorder.log, "()");
}

TEST_F(SceneTest, TheNearestIsTheOneThatMoves) {
  Set("low_mid_freq", 1000.0f);
  Set("high_mid_freq", 1100.0f);
  Drag(Food(1).translated(-6.0f, 0.0f), {0.0f, Down(3.0f)});
  EXPECT_NEAR(Value("low_mid_gain"), -3.0f, 0.1f);
  EXPECT_EQ(Value("high_mid_gain"), 0.0f);
}

TEST_F(SceneTest, TheHintSaysWhatTheMouseIsOver) {
  auto& hint = Find<juce::Label>("hint");
  EXPECT_TRUE(hint.getText().startsWith("Drag one")) << hint.getText();
  AsMouse().mouseMove(Mouse(scene, Food(1)));
  EXPECT_TRUE(hint.getText().startsWith("Low Mid 400 Hz")) << hint.getText();
  EXPECT_TRUE(hint.getText().contains("0.00 dB")) << hint.getText();
  EXPECT_LE(juce::GlyphArrangement::getStringWidth(hint.getFont(), hint.getText()),
            static_cast<float>(hint.getWidth()));
  Set("low_shape", 2.0f);
  AsMouse().mouseMove(Mouse(scene, Food(0)));
  EXPECT_FALSE(hint.getText().contains("dB")) << "A cut has no gain: " << hint.getText();
  AsMouse().mouseExit(Mouse(scene, {}));
  EXPECT_TRUE(hint.getText().startsWith("Drag one"));
  EXPECT_FALSE(AsMouse().hitTest(juce::roundToInt(scene.X(1000.0f)), 10));
}

TEST_F(SceneTest, ACutHasNoUseForItsGain) {
  for (const juce::String id : {"low", "high"}) {
    auto& gain = *Find(id + "_gain").getParentComponent();
    Set(id + "_gain", 9.0f);
    const auto lit = [&] { return Pixels(Picture(gain), Theme().blue); };
    EXPECT_GT(lit(), 50);
    for (float cut : {2.0f, 3.0f, 4.0f}) {
      Set(id + "_shape", cut);
      EXPECT_EQ(lit(), 0) << id;
    }
    Set(id + "_shape", 0.0f);
    EXPECT_GT(lit(), 50);
  }
}

TEST_F(SceneTest, EachSingsWhenThereIsSomethingAtItsFrequency) {
  auto tone = Tone(2500.0f, 0.3f, 0.5f);
  Play(tone);
  EXPECT_GT(scene.Song(2), 0.9f);
  EXPECT_LT(scene.Song(0), 0.1f);
  const auto loud = Picture(scene);
  std::vector<float> silence(4 * kRate);
  Play(silence);
  EXPECT_EQ(scene.Song(2), 0.0f);
  EXPECT_FALSE(Same(loud, Picture(scene)));
}

// After the filters, so a player sees what was done to it.
TEST_F(SceneTest, TheFlamesAreWhatComesOut) {
  const auto flame = [&] {
    auto tone = Tone(2500.0f, 0.01f, 0.5f);
    Play(tone);
    return scene.Song(2);
  };
  const float before = flame();
  Set("high_mid_gain", 12.0f);
  EXPECT_NEAR(flame(), before + 12.0f / 30.0f, 0.05f);
}

TEST_F(SceneTest, OneThatIsOffLooksIt) {
  const auto food = [&] {
    return Picture(scene).getClippedImage(
        juce::Rectangle<float>(60.0f, 60.0f).withCentre(Food(1)).toNearestInt());
  };
  const auto awake = food();
  Set("low_mid_on", 0.0f);
  EXPECT_FALSE(Same(awake, food()));
  Set("low_mid_on", 1.0f);
  EXPECT_TRUE(Same(awake, food()));
  Set("low_mid_width", 3.0f);
  EXPECT_FALSE(Same(awake, food())) << "Nor is it any fatter";
}

TEST_F(SceneTest, NothingIsDrawnAgainUntilSomethingMoves) {
  const auto areas = std::make_shared<audio::testing::RepaintRecorder::Areas>();
  scene.timerCallback();
  scene.setCachedComponentImage(new audio::testing::RepaintRecorder(scene.getLocalBounds(), areas));
  areas->clear();
  scene.timerCallback();
  EXPECT_TRUE(areas->isEmpty());
  Set("low_gain", 2.0f);
  EXPECT_FALSE(areas->isEmpty());
  areas->clear();
  // A host may change its rate with the window open, and the top of the curve with it.
  plugin->setRateAndBufferSizeDetails(96000.0, 1600);
  scene.timerCallback();
  EXPECT_FALSE(areas->isEmpty());
  scene.setCachedComponentImage(nullptr);
}

TEST_F(SceneTest, ItRingsForAsLongAsItSays) {
  EXPECT_LT(plugin->getTailLengthSeconds(), 0.3);
  Set("low_shape", 0.0f);
  Set("low_freq", 30.0f);
  Set("low_width", 0.1f);
  Set("low_gain", 18.0f);
  EXPECT_GT(plugin->getTailLengthSeconds(), 1.0);
}

TEST_F(SceneTest, ItsMarkIsAToastedSandwich) {
  const auto mark = Picture(Find("brand"), 2.0f).getClippedImage(audio::Brand::Mark() * 2);
  const auto at = [&](float x, float y) {
    return mark.getPixelAt(juce::roundToInt(x * static_cast<float>(mark.getWidth())),
                           juce::roundToInt(y * static_cast<float>(mark.getHeight())));
  };
  EXPECT_EQ(Pieces(mark), 1);
  EXPECT_EQ(at(0.17f, 0.35f), Theme().ink) << "the bread";
  EXPECT_EQ(at(0.665f, 0.9f), Theme().ink) << "the cheese";
  EXPECT_EQ(at(0.5f, 0.475f).getAlpha(), 0) << "between them";
  for (float x : {0.285f, 0.505f, 0.725f}) EXPECT_EQ(at(x, 0.3f).getAlpha(), 0) << "from the press";
}

// For the README, and for looking at.
TEST_F(SceneTest, Pictures) {
  Save("initial");
  std::mt19937 random(4);
  std::normal_distribution<float> normal(0.0f, 0.05f);
  std::vector<float> music(2 * kRate);
  double a = 0.0, b = 0.0, c = 0.0;
  for (size_t i = 0; i < music.size(); ++i) {
    const double white = normal(random);
    a = 0.99765 * a + white * 0.0990460;
    b = 0.96300 * b + white * 0.2965164;
    c = 0.57000 * c + white * 1.0526913;
    double notes = 0.0;
    for (float hz : {55.0f, 110.0f, 220.0f, 277.2f, 329.6f, 659.3f, 1108.7f})
      notes += 0.04 * std::sin(2.0 * std::numbers::pi * hz * static_cast<double>(i) / kRate);
    music[i] = static_cast<float>(0.6 * (a + b + c + white * 0.1848) + notes);
  }
  Set("low_shape", 3.0f);
  Set("low_freq", 60.0f);
  Set("low_mid_freq", 280.0f);
  Set("low_mid_gain", -6.0f);
  Set("low_mid_width", 1.6f);
  Set("high_mid_freq", 3000.0f);
  Set("high_mid_gain", 6.0f);
  Set("high_mid_width", 0.8f);
  Set("high_freq", 10000.0f);
  Set("high_gain", 5.0f);
  Play(music);
  AsMouse().mouseMove(Mouse(scene, Food(2)));
  Save("working");
  Set("high_on", 0.0f);
  Set("high_mid_width", 0.1f);
  Set("high_mid_gain", 18.0f);
  Set("low_mid_width", 4.0f);
  AsMouse().mouseMove(Mouse(scene, Food(1)));
  Save("extremes");
}

}  // namespace
}  // namespace panini
