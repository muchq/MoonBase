#include "domains/media/libs/audio/testing/editor_test.h"

#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <cstdlib>
#include <memory>

#include "domains/media/apps/hopscotch/scene.h"
#include "domains/media/libs/audio/testing/play_head.h"
#include "domains/media/libs/audio/ui/brand.h"
#include "domains/media/libs/audio/ui/editor.h"

namespace hopscotch {
namespace {

constexpr int kRate = 48000;

class SceneTest : public audio::testing::EditorTest {
 protected:
  SceneTest() {
    plugin->prepareToPlay(kRate, 1600);
    plugin->setPlayHead(&host);
    host.Play(120.0, 0.0);
  }

  void Set(const juce::String& id, float value) {
    auto& parameter = Parameter(id);
    parameter.setValueNotifyingHost(parameter.convertTo0to1(value));
  }

  // As many frames of the picture, of a steady level.
  void Play(int frames, float level, bool bypassed = false) {
    juce::AudioBuffer<float> audio(2, kRate / 30);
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
  juce::Point<float> First() const { return scene.Squares().front().area.getCentre(); }
  juce::String Reads(const juce::String& id) { return Parameter(id).getCurrentValueAsText(); }

  // How bright a square is, off its number.
  float Lit(size_t i) {
    const auto area = scene.Squares().at(i).area;
    const auto inside = juce::Rectangle<float>(0.6f * area.getWidth(), 0.12f * area.getHeight())
                            .withCentre(area.getRelativePoint(0.5f, 0.82f))
                            .toNearestInt();
    const auto picture = Picture(scene);
    float sum = 0.0f;
    for (int y = inside.getY(); y < inside.getBottom(); ++y)
      for (int x = inside.getX(); x < inside.getRight(); ++x)
        sum += picture.getPixelAt(x, y).getBrightness();
    return sum / static_cast<float>(inside.getWidth() * inside.getHeight());
  }

  void Save(const juce::String& name) {
    const char* const dir = std::getenv("TEST_UNDECLARED_OUTPUTS_DIR");
    if (dir == nullptr) return;
    juce::FileOutputStream out(juce::File(dir).getChildFile(name + ".png"));
    EXPECT_TRUE(juce::PNGImageFormat().writeImageToStream(Picture(*editor, 2.0f), out));
  }

  audio::testing::PlayHead host;
  Scene& scene = Find<Scene>("scene");
};

TEST_F(SceneTest, ASquareIsWhereEachRepeatLandsAndSmallerTheQuieterItIs) {
  Set("note", 0.0f);
  Set("time", 0.5f);
  Set("feedback", 0.5f);
  const auto squares = scene.Squares();
  ASSERT_GE(squares.size(), 6u);
  for (size_t i = 0; i < squares.size(); ++i) {
    EXPECT_NEAR(squares[i].seconds, 0.5f * static_cast<float>(i + 1), 1e-3f);
    EXPECT_NEAR(squares[i].level, std::pow(0.5f, static_cast<float>(i)), 1e-4f);
    EXPECT_NEAR(squares[i].area.getCentreX(), scene.Across(squares[i].seconds), 0.01f);
    if (i > 0) EXPECT_LT(squares[i].area.getWidth(), squares[i - 1].area.getWidth());
  }
  Set("feedback", 0.0f);
  EXPECT_EQ(scene.Squares().size(), 1u);
}

TEST_F(SceneTest, SquaresNeverOverlap) {
  Set("note", 0.0f);
  for (float time : {0.02f, 0.1f, 0.25f, 0.375f, 1.0f})
    for (float feedback : {0.4f, 1.0f}) {
      Set("time", time);
      Set("feedback", feedback);
      const auto squares = scene.Squares();
      for (size_t i = 1; i < squares.size(); ++i)
        EXPECT_GT(squares[i].area.getX(), squares[i - 1].area.getRight()) << time << " " << i;
    }
}

TEST_F(SceneTest, DustBlowsAcrossWithTheSound) {
  Play(1, 0.0f);
  const auto specks = [&](float seconds) {
    const auto area = juce::Rectangle<float>(16.0f, 60.0f)
                          .withCentre({scene.Across(seconds), First().y})
                          .toNearestInt();
    return Pixels(Picture(scene).getClippedImage(area).createCopy(), kWhite);
  };
  const int none = specks(0.1f);
  Play(1, 0.9f);
  EXPECT_NEAR(specks(0.1f), none, 2);
  Play(3, 0.0f);
  EXPECT_GT(specks(0.1f), none + 5);
  Play(3, 0.0f);
  EXPECT_NEAR(specks(0.1f), none, 2);
}

TEST_F(SceneTest, PingPongHasRoomForItsName) {
  EXPECT_LE(juce::GlyphArrangement::getStringWidth(audio::look::Type(), "Ping-Pong"),
            static_cast<float>(Find("ping_pong").getWidth()));
}

TEST_F(SceneTest, EverySquareIsInTheWindowWhateverTheSettings) {
  Set("note", 0.0f);
  for (float time : {0.001f, 0.05f, 4.0f})
    for (float feedback : {0.0f, 1.0f})
      for (float ping_pong : {0.0f, 1.0f}) {
        Set("time", time);
        Set("feedback", feedback);
        Set("ping_pong", ping_pong);
        const auto squares = scene.Squares();
        ASSERT_FALSE(squares.empty());
        for (const auto& square : squares)
          EXPECT_TRUE(scene.getLocalBounds().toFloat().contains(square.area)) << time;
        EXPECT_TRUE(scene.getLocalBounds().toFloat().contains(scene.Stone())) << time;
      }
}

TEST_F(SceneTest, TheSquaresKeepToTheSong) {
  EXPECT_NEAR(scene.Squares().front().seconds, 0.375f, 1e-4f);
  host.Play(60.0, 0.0);
  Play(1, 0.0f);
  EXPECT_NEAR(scene.Squares().front().seconds, 0.75f, 1e-4f);
  EXPECT_EQ(scene.Every(), "A hop every 750 ms");
}

TEST_F(SceneTest, PingPongStepsToEachSide) {
  Set("ping_pong", 1.0f);
  const auto squares = scene.Squares();
  EXPECT_LT(squares[0].area.getCentreY(), squares[1].area.getCentreY() - 20.0f);
  EXPECT_FLOAT_EQ(squares[0].area.getCentreY(), squares[2].area.getCentreY());
}

TEST_F(SceneTest, DraggingTheFirstSquareSetsTheTimeWithTheMouse) {
  Set("note", 0.0f);
  Drag(First(), {scene.Across(0.8f) - scene.Across(0.3f), 40.0f});
  EXPECT_NEAR(Value("time"), 0.8f, 0.01f);
  EXPECT_NEAR(Value("feedback"), 0.4f, 1e-3f);
  Drag(First(), {2000.0f, 0.0f});
  EXPECT_NEAR(Value("time"), 4.0f, 1e-3f);
  Drag(First(), {-2000.0f, 0.0f});
  EXPECT_NEAR(Value("time"), 0.001f, 1e-4f);
}

TEST_F(SceneTest, WithASongToKeepToItStepsThroughTheNotes) {
  const float time = Value("time");
  Drag(First(), {scene.Across(0.5f) - scene.Across(0.375f), 0.0f});
  EXPECT_EQ(Reads("note"), "1/4");
  Drag(First(), {scene.Across(0.24f) - scene.Across(0.5f), 0.0f});
  EXPECT_EQ(Reads("note"), "1/8");
  Drag(First(), {2000.0f, 0.0f});
  EXPECT_EQ(Reads("note"), "1 bar");
  Drag(First(), {-2000.0f, 0.0f});
  EXPECT_EQ(Reads("note"), "1/32 triplet") << "And never lets go of the song";
  EXPECT_EQ(Value("time"), time);
}

// Slowly enough, a long note is halved to where a shorter one is.
TEST_F(SceneTest, WhereTwoNotesMeetItKeepsTheOneItHas) {
  host.Play(50.0, 0.0);
  Play(1, 0.0f);
  for (const char* note : {"1 bar", "1/2"}) {
    auto& choice = dynamic_cast<juce::AudioParameterChoice&>(Parameter("note"));
    Set("note", static_cast<float>(choice.choices.indexOf(note)));
    Drag(First(), {1.0f, 0.0f});
    EXPECT_EQ(Reads("note"), note);
  }
  Set("note", 12.0f);
  Drag(First(), {scene.Across(2.4f) - First().x, 0.0f});
  EXPECT_EQ(Reads("note"), "1/2") << "The one that isn't halved";
}

TEST_F(SceneTest, DraggingTheStoneSetsTheFeedbackWithTheMouse) {
  const auto before = scene.Stone().getCentre();
  Drag(before, {30.0f, -20.0f});
  EXPECT_GT(Value("feedback"), 0.5f);
  EXPECT_NEAR(scene.Stone().getCentreY(), before.y - 20.0f, 0.5f);
  EXPECT_EQ(Reads("note"), "1/8 dotted");
  Drag(scene.Stone().getCentre(), {0.0f, -1000.0f});
  EXPECT_EQ(Value("feedback"), 1.0f);
  Drag(scene.Stone().getCentre(), {0.0f, 1000.0f});
  EXPECT_EQ(Value("feedback"), 0.0f);
}

TEST_F(SceneTest, ADoubleClickPutsItBack) {
  Set("note", 3.0f);
  Set("feedback", 0.9f);
  AsMouse().mouseDoubleClick(Mouse(scene, First()));
  EXPECT_EQ(Reads("note"), "1/8 dotted");
  AsMouse().mouseDoubleClick(Mouse(scene, scene.Stone().getCentre()));
  EXPECT_NEAR(Value("feedback"), 0.4f, 1e-3f);
}

TEST_F(SceneTest, TheHintSaysWhatTheMouseIsOverAndWhichWayItGoes) {
  auto& hint = Find<juce::Label>("hint");
  const auto invitation = hint.getText();
  const auto says = [&](juce::Point<float> at) {
    AsMouse().mouseMove(Mouse(scene, at));
    return hint.getText();
  };
  EXPECT_TRUE(says(First()).startsWith("Sync 1/8 dotted")) << hint.getText();
  EXPECT_TRUE(hint.getText().containsChar(0x2194)) << "Across";
  EXPECT_EQ(scene.getMouseCursor(), juce::MouseCursor::LeftRightResizeCursor);
  EXPECT_TRUE(says(scene.Stone().getCentre()).startsWith("Feedback 40%")) << hint.getText();
  EXPECT_TRUE(hint.getText().containsChar(0x2195)) << "Up and down";
  EXPECT_EQ(scene.getMouseCursor(), juce::MouseCursor::UpDownResizeCursor);
  Set("note", 0.0f);
  EXPECT_TRUE(says(First()).startsWith("Time 300 ms")) << hint.getText();
  AsMouse().mouseExit(Mouse(scene, {}));
  EXPECT_EQ(hint.getText(), invitation);
  EXPECT_EQ(scene.getMouseCursor(), juce::MouseCursor::NormalCursor);
  EXPECT_FALSE(AsMouse().hitTest(4, 4));
}

TEST_F(SceneTest, EachSquareLightsUpAsTheSoundGetsToIt) {
  Set("note", 0.0f);
  Set("time", 0.5f);
  Set("feedback", 0.7f);
  Play(1, 0.0f);
  const float dark = Lit(0);
  Play(1, 0.9f);
  Play(14, 0.0f);
  EXPECT_NEAR(Lit(0), dark, 0.02f) << "Not there yet";
  Play(1, 0.0f);
  EXPECT_GT(Lit(0), dark + 0.2f);
  EXPECT_NEAR(Lit(1), dark, 0.02f);
  Play(15, 0.0f);
  EXPECT_NEAR(Lit(0), dark, 0.02f);
  EXPECT_GT(Lit(1), dark + 0.15f);
  Play(30, 0.9f, true);
  EXPECT_NEAR(Lit(0), dark, 0.02f) << "Bypassed, there are no repeats";
}

// A host's block can last longer than a frame.
TEST_F(SceneTest, AFrameWithNoBlockIsNotSilence) {
  Set("note", 0.0f);
  Set("time", 0.1f);
  Play(1, 0.0f);
  const float dark = Lit(0);
  Play(1, 0.9f);
  for (int i = 0; i < 6; ++i) scene.timerCallback();
  EXPECT_GT(Lit(0), dark + 0.2f);
  for (int i = 0; i < 20; ++i) scene.timerCallback();
  EXPECT_NEAR(Lit(0), dark, 0.02f) << "Once the host has stopped";
}

TEST_F(SceneTest, EveryControlOfThePictureRedrawsIt) {
  for (const char* id : {"note", "feedback", "ping_pong", "low_cut", "high_cut", "time"}) {
    if (juce::String(id) == "time") Set("note", 0.0f);
    const auto before = Picture(scene);
    const auto repaints = std::make_shared<audio::testing::RepaintRecorder::Areas>();
    scene.setCachedComponentImage(
        new audio::testing::RepaintRecorder(scene.getLocalBounds(), repaints));
    Parameter(id).setValueNotifyingHost(Parameter(id).getValue() > 0.7f ? 0.0f : 0.9f);
    EXPECT_FALSE(repaints->isEmpty()) << id;
    scene.setCachedComponentImage(nullptr);
    EXPECT_FALSE(Same(before, Picture(scene))) << id;
  }
}

TEST_F(SceneTest, ItSaysHowLongTheRepeatsTake) {
  EXPECT_EQ(scene.Every(), "A hop every 375 ms");
  Set("note", 0.0f);
  Set("time", 0.0025f);
  EXPECT_EQ(scene.Every(), "A hop every 2.5 ms");
  Set("time", 1.5f);
  EXPECT_EQ(scene.Every(), "A hop every 1.50 s");
  Set("feedback", 0.5f);
  EXPECT_EQ(scene.Fades(), "Fades in 21.0 s");
  Set("feedback", 0.95f);
  EXPECT_EQ(scene.Fades(), "Fades in 4.5 min");
  Set("feedback", 1.0f);
  EXPECT_EQ(scene.Fades(), "Never fades");
  Set("time", 0.9996f);
  EXPECT_EQ(scene.Every(), "A hop every " + Reads("time"));
}

TEST_F(SceneTest, ASongLeavesTimeUnused) {
  auto& time = *Find("time").getParentComponent();
  EXPECT_EQ(Pixels(Picture(time), Theme().blue), 0);
  Set("note", 0.0f);
  EXPECT_GT(Pixels(Picture(time), Theme().blue), 50);
}

TEST_F(SceneTest, ItsMarkIsThreeSquaresAndAStone) {
  const auto mark = Picture(Find("brand"), 2.0f).getClippedImage(audio::Brand::Mark() * 2);
  EXPECT_EQ(Pieces(mark.createCopy()), 4);
}

TEST(MeterTest, KeepsTheMostUntilItIsTaken) {
  Meter meter;
  EXPECT_FALSE(meter.Take().has_value());
  meter.Add(0.5f, {.bpm = 90.0, .bar = 3.0, .position = 8.0});
  meter.Add(0.2f, {.bpm = 100.0, .bar = 3.0, .position = 9.0});
  EXPECT_EQ(meter.Take(), 0.5f);
  EXPECT_FALSE(meter.Take().has_value());
  EXPECT_EQ(meter.song().bpm, 100.0);
  EXPECT_EQ(meter.song().bar, 3.0);
  meter.Add(0.0f, {});
  EXPECT_EQ(meter.Take(), 0.0f) << "Silence is something";
}

// For the README, and for looking at.
TEST_F(SceneTest, Pictures) {
  Save("initial");
  const auto hits = [&](int apart, int times) {
    for (int i = 0; i < times; ++i)
      for (int f = 0; f < apart; ++f) Play(1, 0.9f * std::pow(0.6f, static_cast<float>(f)));
  };
  Set("feedback", 0.7f);
  hits(45, 3);
  hits(13, 1);
  Save("working");
  Set("note", 9.0f);
  Set("ping_pong", 1.0f);
  hits(30, 3);
  hits(9, 1);
  Save("ping_pong");
}

}  // namespace
}  // namespace hopscotch
