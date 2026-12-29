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
#include "domains/media/libs/audio/ui/controls.h"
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

// What comes out after a click, beside where the curve is drawn.
TEST_F(SceneTest, TheCurveIsWhatTheFiltersDo) {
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
        if (db > -60.0f) EXPECT_NEAR(scene.CurveDb(hz), db, 0.05f) << hz << " at " << rate;
      }
    }
  }
}

// It is the only thing there that is so dark.
TEST_F(SceneTest, TheCurveIsDrawnWhereItIs) {
  const auto drawn = [&](float hz) {
    const auto picture = Picture(scene);
    const int x = juce::roundToInt(scene.X(hz)), y = juce::roundToInt(scene.Y(scene.CurveDb(hz)));
    float least = 1.0f;
    for (int near = y - 1; near <= y + 1; ++near)
      least = std::min(least, picture.getPixelAt(x, near).getBrightness());
    return least;
  };
  // Clear of the points and their widths.
  for (float gain : {0.0f, 12.0f, -12.0f}) {
    Set("high_mid_gain", gain);
    for (float hz : {40.0f, 200.0f, 1500.0f, 4000.0f, 18000.0f})
      EXPECT_LT(drawn(hz), 0.35f) << hz << " with " << gain;
  }
}

TEST_F(SceneTest, TheSpectrumIsDrawnWhereItIs) {
  auto tone = Tone(1000.0f, 0.1f, 0.5f);
  const auto before = Picture(scene);
  Play(tone);
  const auto after = Picture(scene);
  const int x = juce::roundToInt(scene.X(1000.0f));
  const auto changed = [&](float db) {
    const int y = juce::roundToInt(scene.SpectrumY(db));
    return before.getPixelAt(x, y) != after.getPixelAt(x, y);
  };
  EXPECT_TRUE(changed(-60.0f));
  EXPECT_FALSE(changed(-10.0f));
}

TEST_F(SceneTest, OutputIsHeardButIsNotInTheCurve) {
  const auto peak = [&] {
    plugin->reset();
    auto tone = Tone(1000.0f, 0.5f, 0.2f);
    Play(tone);
    return *std::max_element(tone.begin(), tone.end());
  };
  EXPECT_NEAR(peak(), 0.5f, 0.001f);
  Set("output", -6.0f);
  EXPECT_NEAR(peak(), 0.5f * juce::Decibels::decibelsToGain(-6.0f), 0.001f);
  EXPECT_EQ(scene.CurveDb(1000.0f), 0.0f);
}

TEST_F(SceneTest, ABypassIsWhatCameIn) {
  Set("low_mid_gain", 12.0f);
  Set("output", -6.0f);
  const auto tone = Tone(400.0f, 0.3f, 0.03f);
  for (bool bypassed : {true, false}) {
    plugin->reset();
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> audio(2, 1440);
    for (int c = 0; c < 2; ++c) audio.copyFrom(c, 0, tone.data(), 1440);
    bypassed ? plugin->processBlockBypassed(audio, midi) : plugin->processBlock(audio, midi);
    EXPECT_EQ(std::equal(tone.begin(), tone.end(), audio.getReadPointer(1)), bypassed);
  }
}

TEST_F(SceneTest, ABareNumberIsInTheUnitShownWhereItFits) {
  const auto typed = [&](float hz, const char* text) {
    Set("high_freq", hz);
    auto& knob = dynamic_cast<audio::Knob&>(*Find("high_freq").getParentComponent());
    juce::Component& mouse = knob;
    const auto at = Mouse(knob, {knob.getWidth() / 2.0f, knob.getHeight() - 4.0f});
    mouse.mouseDown(at);
    mouse.mouseUp(at);
    auto& box = Find<juce::TextEditor>("high_freq typed");
    box.setText(text, juce::dontSendNotification);
    box.onReturnKey();
    return Value("high_freq");
  };
  EXPECT_NEAR(typed(8000.0f, "10"), 10000.0f, 1.0f);
  EXPECT_NEAR(typed(8000.0f, "20"), 20000.0f, 1.0f);
  EXPECT_NEAR(typed(8000.0f, "0.5"), 500.0f, 1.0f);
  EXPECT_NEAR(typed(8000.0f, "500"), 500.0f, 1.0f) << "There is no 500 kHz";
  EXPECT_NEAR(typed(8000.0f, "500 Hz"), 500.0f, 1.0f);
  EXPECT_NEAR(typed(400.0f, "600"), 600.0f, 1.0f);
  EXPECT_NEAR(typed(400.0f, "2.5k"), 2500.0f, 1.0f);
}

TEST_F(SceneTest, EachPointIsOnTheCurve) {
  Set("low_mid_gain", 6.0f);
  Set("high_mid_gain", -9.0f);
  Set("high_gain", 5.0f);
  for (size_t i = 0; i < kBands.size(); ++i) {
    const float hz = Value(kBands[i].freq);
    EXPECT_NEAR(scene.At(i).x, scene.X(hz), 0.01f);
    EXPECT_NEAR(scene.At(i).y, scene.Y(scene.CurveDb(hz)), 0.01f);
    EXPECT_NEAR(scene.Hz(scene.X(hz)), hz, 0.01f * hz);
  }
  // And stay in the picture, wherever it goes.
  for (const auto& ids : kBands) {
    Set(ids.freq, 20000.0f);
    Set(ids.gain, 18.0f);
  }
  EXPECT_GE(scene.At(1).y, Scene::kPoint / 2.0f);
  EXPECT_LE(scene.At(1).x, static_cast<float>(scene.getWidth()));
  for (const auto& ids : kBands) {
    Set(ids.freq, 20.0f);
    Set(ids.gain, -18.0f);
  }
  EXPECT_LE(scene.At(1).y, static_cast<float>(scene.getHeight()));
  EXPECT_GE(scene.At(1).x, 0.0f);
}

TEST_F(SceneTest, EachGoesWithTheMouse) {
  for (size_t i = 0; i < kBands.size(); ++i) {
    const auto& ids = kBands[i];
    const float hz = Value(ids.freq);
    const juce::Point<float> by(scene.X(1.5f * hz) - scene.X(hz), Down(5.0f));
    const auto was = scene.At(i);
    Drag(scene.At(i), by);
    EXPECT_NEAR(Value(ids.freq), 1.5f * hz, 0.02f * hz) << ids.name;
    // A shelf has only half its gain there.
    EXPECT_NEAR(Value(ids.gain), ids.shape == nullptr ? -5.0f : -10.0f, 0.1f) << ids.name;
    EXPECT_LT(scene.At(i).getDistanceFrom(was + by), 6.0f) << ids.name;
    Drag(scene.At(i), {-3000.0f, -3000.0f});
    EXPECT_EQ(Value(ids.freq), 20.0f);
    EXPECT_EQ(Value(ids.gain), 18.0f);
    Set(ids.freq, hz);
    Set(ids.gain, 0.0f);
  }
}

TEST_F(SceneTest, DraggingACutBendsItsCorner) {
  Set("low_shape", 3.0f);
  const float up = scene.CurveDb(100.0f);
  Drag(scene.At(0), {0.0f, -Down(9.0f)});
  EXPECT_NEAR(scene.CurveDb(100.0f), up + 9.0f, 0.2f);
  EXPECT_EQ(Value("low_gain"), 0.0f);
  Drag(scene.At(0), {0.0f, 3000.0f});
  EXPECT_EQ(Value("low_width"), 4.0f);
}

TEST_F(SceneTest, ScrollingWidensItsBand) {
  Scroll(scene.At(1), 0.5f);
  EXPECT_NEAR(Value("low_mid_width"), std::numbers::sqrt2_v<float>, 0.01f);
  Scroll(scene.At(1), -0.5f);
  Scroll(scene.At(1), -0.5f);
  EXPECT_NEAR(Value("low_mid_width"), 1.0f / std::numbers::sqrt2_v<float>, 0.01f);
  for (int i = 0; i < 20; ++i) Scroll(scene.At(1), -1.0f);
  EXPECT_NEAR(Value("low_mid_width"), 0.1f, 1e-4f);
  Scroll({scene.X(1000.0f), scene.Y(-20.0f)}, 1.0f);  // On nothing.
  EXPECT_EQ(Value("high_mid_width"), 1.0f);
}

TEST_F(SceneTest, ADoubleClickPutsItBack) {
  Set("high_mid_freq", 3000.0f);
  Set("high_mid_gain", 9.0f);
  Set("high_mid_width", 3.0f);
  Set("low_gain", 3.0f);
  AsMouse().mouseDoubleClick(Mouse(scene, scene.At(2)));
  EXPECT_NEAR(Value("high_mid_freq"), 2500.0f, 1.0f);
  EXPECT_NEAR(Value("high_mid_gain"), 0.0f, 1e-4f);
  EXPECT_NEAR(Value("high_mid_width"), 1.0f, 1e-3f);
  EXPECT_NEAR(Value("low_gain"), 3.0f, 1e-4f);
}

TEST_F(SceneTest, ADragIsOneGestureOfWhatItMoves) {
  const auto seen = [&](const char* id) {
    Recorder recorder;
    Parameter(id).addListener(&recorder);
    Drag(scene.At(0), {20.0f, 20.0f});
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
  const auto point = scene.At(1);
  AsMouse().mouseDown(Mouse(scene, point));
  AsMouse().mouseDown(Mouse(scene, scene.At(2)));
  AsMouse().mouseDown(Mouse(scene, {1.0f, 1.0f}));  // On nothing.
  AsMouse().mouseMove(Mouse(scene, scene.At(2)));
  AsMouse().mouseExit(Mouse(scene, {}));
  Scroll(scene.At(2), 1.0f);
  AsMouse().mouseUp(Mouse(scene, point));
  Parameter("low_mid_gain").removeListener(&first);
  Parameter("high_mid_gain").removeListener(&second);
  EXPECT_EQ(first.log, "()");
  EXPECT_EQ(second.log, "");
  EXPECT_EQ(Value("high_mid_width"), 1.0f);
  // Automation can make it a cut in the middle of a drag.
  Recorder gain, width;
  Parameter("low_gain").addListener(&gain);
  Parameter("low_width").addListener(&width);
  AsMouse().mouseDown(Mouse(scene, scene.At(0)));
  Set("low_shape", 2.0f);
  AsMouse().mouseUp(Mouse(scene, scene.At(0)));
  Parameter("low_gain").removeListener(&gain);
  Parameter("low_width").removeListener(&width);
  EXPECT_EQ(gain.log, "()");
  EXPECT_EQ(width.log, "");
}

TEST_F(SceneTest, ClosingTheWindowEndsADrag) {
  Recorder recorder;
  Parameter("high_freq").addListener(&recorder);
  AsMouse().mouseDown(Mouse(scene, scene.At(3)));
  Close();
  Parameter("high_freq").removeListener(&recorder);
  EXPECT_EQ(recorder.log, "()");
}

TEST_F(SceneTest, TheNearestIsTheOneThatMoves) {
  Set("low_mid_freq", 1000.0f);
  Set("high_mid_freq", 1100.0f);
  Drag(scene.At(1).translated(-6.0f, 0.0f), {0.0f, Down(3.0f)});
  EXPECT_NEAR(Value("low_mid_gain"), -3.0f, 0.1f);
  EXPECT_EQ(Value("high_mid_gain"), 0.0f);
}

TEST_F(SceneTest, TheHintSaysWhatTheMouseIsOver) {
  auto& hint = Find<juce::Label>("hint");
  EXPECT_TRUE(hint.getText().startsWith("Drag a point")) << hint.getText();
  AsMouse().mouseMove(Mouse(scene, scene.At(1)));
  EXPECT_TRUE(hint.getText().startsWith("Low Mid 400 Hz")) << hint.getText();
  EXPECT_TRUE(hint.getText().contains("0.00 dB")) << hint.getText();
  EXPECT_LE(juce::GlyphArrangement::getStringWidth(hint.getFont(), hint.getText()),
            static_cast<float>(hint.getWidth()));
  Set("low_shape", 2.0f);
  AsMouse().mouseMove(Mouse(scene, scene.At(0)));
  EXPECT_FALSE(hint.getText().contains("dB")) << "A cut has no gain: " << hint.getText();
  AsMouse().mouseExit(Mouse(scene, {}));
  EXPECT_TRUE(hint.getText().startsWith("Drag a point"));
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

// After the filters, so a player sees what was done to it.
TEST_F(SceneTest, TheSpectrumIsWhatComesOut) {
  const auto level = [&] {
    auto tone = Tone(2500.0f, 0.01f, 0.5f);
    Play(tone);
    return scene.spectrum().db()[84];  // 2.56 kHz.
  };
  const float before = level();
  Set("high_mid_gain", 12.0f);
  EXPECT_NEAR(level(), before + 12.0f, 0.5f);
}

TEST_F(SceneTest, OneThatIsOffLooksIt) {
  const auto point = [&] {
    return Picture(scene).getClippedImage(juce::Rectangle<float>(Scene::kPoint, Scene::kPoint)
                                              .withCentre(scene.At(1))
                                              .toNearestInt());
  };
  const auto on = point();
  Set("low_mid_on", 0.0f);
  EXPECT_FALSE(Same(on, point()));
  Set("low_mid_on", 1.0f);
  EXPECT_TRUE(Same(on, point()));
}

// So that a drag shows what it does, though nobody can hear it yet.
TEST_F(SceneTest, OneThatIsOffIsWhereItWouldBe) {
  Set("low_mid_on", 0.0f);
  const auto was = scene.At(1);
  Drag(was, {0.0f, Down(5.0f)});
  EXPECT_NEAR(Value("low_mid_gain"), -5.0f, 0.1f);
  EXPECT_NEAR(scene.CurveDb(400.0f), 0.0f, 0.01f);
  const auto off = scene.At(1);
  EXPECT_NEAR(off.y, was.y + Down(5.0f), 1.0f);
  Set("low_mid_on", 1.0f);
  EXPECT_NEAR(scene.At(1).y, off.y, 0.01f);
}

TEST_F(SceneTest, TheMouseShowsHowWideABandIs) {
  Set("low_mid_width", 2.0f);
  Set("low_mid_gain", 6.0f);
  const auto before = Picture(scene);
  AsMouse().mouseMove(Mouse(scene, scene.At(1)));
  const auto over = Picture(scene);
  // Above what the band does there, which shows too.
  const auto changed = [&](float hz) {
    const auto at = juce::Point<float>(scene.X(hz), scene.At(1).y).roundToInt();
    return before.getPixelAt(at.x, at.y) != over.getPixelAt(at.x, at.y);
  };
  EXPECT_TRUE(changed(400.0f / 1.9f));
  EXPECT_TRUE(changed(400.0f * 1.9f));
  EXPECT_FALSE(changed(400.0f / 2.2f));
  EXPECT_FALSE(changed(400.0f * 2.2f));
}

TEST_F(SceneTest, EachBandsCardIsMarkedInItsColour) {
  const auto picture = Picture(*editor);
  for (size_t i = 0; i < kBands.size(); ++i) {
    const auto at = scene.At(i) + scene.getPosition().toFloat();
    const auto colour = picture.getPixelAt(juce::roundToInt(at.x), juce::roundToInt(at.y));
    const auto* card = Find(kBands[i].freq).findParentComponentOfClass<audio::Section>();
    ASSERT_NE(card, nullptr);
    EXPECT_GT(Pixels(Picture(*const_cast<audio::Section*>(card)), card->dot), 20);
    EXPECT_LT(std::abs(colour.getHue() - card->dot.getHue()), 0.05f) << kBands[i].name;
  }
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

TEST_F(SceneTest, ItsMarkIsTwoHalvesWithACurveBetween) {
  const auto mark = Picture(Find("brand"), 2.0f).getClippedImage(audio::Brand::Mark() * 2);
  const auto at = [&](float x, float y) {
    return mark.getPixelAt(juce::roundToInt(x * static_cast<float>(mark.getWidth())),
                           juce::roundToInt(y * static_cast<float>(mark.getHeight())));
  };
  EXPECT_EQ(Pieces(mark), 2);
  EXPECT_EQ(at(0.3f, 0.3f), Theme().ink);
  EXPECT_EQ(at(0.58f, 0.7f), Theme().ink);
  EXPECT_EQ(at(0.15f, 0.6f).getAlpha(), 0);
  EXPECT_EQ(at(0.58f, 0.36f).getAlpha(), 0);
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
  AsMouse().mouseMove(Mouse(scene, scene.At(2)));
  Save("working");
  Set("high_on", 0.0f);
  Set("high_mid_width", 0.1f);
  Set("high_mid_gain", 18.0f);
  Set("low_mid_width", 4.0f);
  AsMouse().mouseMove(Mouse(scene, scene.At(1)));
  Save("extremes");
}

}  // namespace
}  // namespace panini
