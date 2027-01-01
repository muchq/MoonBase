#include "domains/media/libs/audio/testing/editor_test.h"

#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <cstdlib>
#include <memory>
#include <utility>

#include "domains/media/apps/multienvelope/drawn.h"
#include "domains/media/apps/multienvelope/parameters.h"
#include "domains/media/apps/multienvelope/scene.h"
#include "domains/media/libs/audio/plugin/plugin.h"
#include "domains/media/libs/audio/ui/controls.h"

namespace multienvelope {
namespace {

constexpr int kRate = 48000;
constexpr size_t kLfo1 = kEnvelopes;

// Counts the gestures on one parameter.
struct Gestures final : juce::AudioProcessorParameter::Listener {
  explicit Gestures(juce::AudioProcessorParameter& parameter) : parameter_(parameter) {
    parameter_.addListener(this);
  }
  ~Gestures() override { parameter_.removeListener(this); }
  void parameterValueChanged(int, float) override { EXPECT_EQ(began, ended + 1); }
  void parameterGestureChanged(int, bool starting) override { ++(starting ? began : ended); }

  juce::AudioProcessorParameter& parameter_;
  int began = 0, ended = 0;
};

class SceneTest : public audio::testing::EditorTest {
 protected:
  SceneTest() { plugin->prepareToPlay(kRate, 1600); }

  void Set(const juce::String& id, float value) {
    auto& parameter = Parameter(id);
    parameter.setValueNotifyingHost(parameter.convertTo0to1(value));
    scene->timerCallback();
  }

  // A frame of the picture, a thirtieth of a second after the one before.
  void Play(int frames, const juce::MidiMessage* message = nullptr) {
    juce::AudioBuffer<float> audio(plugin->getTotalNumOutputChannels(), kRate / 30);
    for (int f = 0; f < frames; ++f) {
      juce::MidiBuffer midi;
      if (f == 0 && message != nullptr) midi.addEvent(*message, 0);
      plugin->processBlock(audio, midi);
      scene->timerCallback();
    }
  }

  void Pick(size_t output) {
    scene->mouseDown(Mouse(*scene, scene->Tile(output).getCentre()));
    scene->timerCallback();
  }

  juce::MouseEvent With(juce::ModifierKeys keys, juce::Point<float> at, int clicks = 1) {
    const auto now = juce::Time::getCurrentTime();
    return {juce::Desktop::getInstance().getMainMouseSource(),
            at,
            keys,
            0.0f,
            0.0f,
            0.0f,
            0.0f,
            0.0f,
            scene,
            scene,
            now,
            at,
            now,
            clicks,
            false};
  }

  // Presses the left button at `from`, moves by `by` and lets go.
  void Drag(juce::Point<float> from, juce::Point<float> by, bool shift = false, int clicks = 1) {
    const juce::ModifierKeys keys(juce::ModifierKeys::leftButtonModifier |
                                  (shift ? juce::ModifierKeys::shiftModifier : 0));
    scene->mouseDown(With(keys, from, clicks));
    // In steps, as a hand moves.
    for (int step = 1; step <= 8; ++step)
      scene->mouseDrag(With(keys, from + by * (static_cast<float>(step) / 8.0f), clicks));
    scene->mouseUp(With(keys, from + by, clicks));
    scene->timerCallback();
  }
  void Click(juce::Point<float> at) { Drag(at, {}); }
  // As JUCE tells it: both clicks whole, and then that they were two.
  void DoubleClick(juce::Point<float> at) {
    Click(at);
    Drag(at, {}, false, 2);
    scene->mouseDoubleClick(With(juce::ModifierKeys::leftButtonModifier, at, 2));
    scene->timerCallback();
  }

  // Whether a tile looks the same in two pictures of the scene.
  bool SameTile(size_t output, const juce::Image& a, const juce::Image& b) {
    const auto tile = scene->Tile(output).toNearestInt();
    return Same(a.getClippedImage(tile), b.getClippedImage(tile));
  }

  Shape Drawn(size_t output) {
    return Read(dynamic_cast<audio::Plugin&>(*plugin).presets().attachment().data)[output];
  }

  // Whether a control is on the page that shows.
  bool InSight(const juce::String& id) {
    for (const juce::Component* each = &Find(id); each != editor.get();
         each = each->getParentComponent())
      if (!each->isVisible()) return false;
    return true;
  }
  bool InUse(const juce::String& id) {
    return dynamic_cast<audio::Control&>(*Find(id).getParentComponent()).in_use();
  }

  void Save(const juce::String& name) {
    const char* const dir = std::getenv("TEST_UNDECLARED_OUTPUTS_DIR");
    if (dir == nullptr) return;
    juce::FileOutputStream out(juce::File(dir).getChildFile(name + ".png"));
    EXPECT_TRUE(juce::PNGImageFormat().writeImageToStream(Picture(*editor, 2.0f), out));
  }

  Scene* scene = &Find<Scene>("scene");
};

TEST_F(SceneTest, ATilePicksWhatTheCardShows) {
  EXPECT_TRUE(InSight(id::kEnvelope[0].attack));
  Pick(kLfo1 + 1);
  EXPECT_FALSE(InSight(id::kEnvelope[0].attack));
  EXPECT_TRUE(InSight(id::kLfo[1].rate));
  EXPECT_FALSE(InSight(id::kLfo[0].rate));
  for (size_t i = 0; i < kOutputs; ++i) {
    EXPECT_FALSE(scene->Tile(i).isEmpty());
    EXPECT_TRUE(scene->getLocalBounds().toFloat().contains(scene->Tile(i)));
    EXPECT_FALSE(scene->Tile(i).intersects(scene->Plot()));
  }
}

// For whoever can't click on a tile.
TEST_F(SceneTest, AKeyOnTheCardPicksToo) {
  for (auto* component : Descendants())
    if (component->getComponentID() == "edit LFO 3" &&
        component->getParentComponent()->isVisible()) {
      dynamic_cast<juce::Button&>(*component).onClick();
      break;
    }
  EXPECT_TRUE(InSight(id::kLfo[2].rate));
  EXPECT_FALSE(InSight(id::kEnvelope[0].attack));
}

TEST_F(SceneTest, TheNextEditorOpensWithTheSamePick) {
  Pick(6);
  Close();
  editor.reset(plugin->createEditorAndMakeActive());
  scene = &Find<Scene>("scene");
  EXPECT_TRUE(InSight(id::kLfo[2].rate));
}

TEST_F(SceneTest, AnAdsrsCornersSetItsTimesAndSustain) {
  const auto& ids = id::kEnvelope[0];
  const float third = scene->Plot().getWidth() / 3.0f;
  for (const char* time : {ids.attack, ids.decay, ids.release}) {
    Set(time, 0.1f);
    const float before = Parameter(time).getValue();
    Gestures gestures(Parameter(time));
    const int corner = time == ids.attack ? 1 : time == ids.decay ? 2 : 4;
    Drag(scene->SpotOf(corner), {0.25f * third, 0.0f});
    EXPECT_NEAR(Parameter(time).getValue(), before + 0.25f, 0.01f) << time;
    EXPECT_EQ(gestures.began, 1);
    EXPECT_EQ(gestures.ended, 1);
    // The corner went with the mouse.
    EXPECT_NEAR(scene->SpotOf(corner).x - scene->SpotOf(corner - 1).x,
                Parameter(time).getValue() * third, 0.5f)
        << time;
  }
  Set(ids.sustain, 0.5f);
  for (const int corner : {2, 3}) {
    const float before = Value(ids.sustain);
    Drag(scene->SpotOf(corner), {0.0f, -0.1f * scene->Plot().getHeight()});
    EXPECT_NEAR(Value(ids.sustain), before + 0.1f, 0.01f) << corner;
  }
  EXPECT_NEAR(scene->SpotOf(2).y, scene->Spot(0.0f, Value(ids.sustain)).y, 0.5f);
}

TEST_F(SceneTest, AnAdsrsStretchesBendTowardsTheMouse) {
  const auto& ids = id::kEnvelope[0];
  for (const char* time : {ids.attack, ids.decay, ids.release}) Set(time, 1.0f);
  Set(ids.sustain, 0.5f);
  const auto middle = [&](int stretch) {
    const float x = 0.5f * (scene->Shown()[stretch].x + scene->Shown()[stretch + 1].x);
    return scene->Spot(x, scene->Shown().At(x));
  };
  for (const auto& [stretch, bend] :
       {std::pair{0, ids.attack_bend}, {1, ids.decay_bend}, {3, ids.release_bend}}) {
    Set(bend, 0.0f);
    const float before = middle(stretch).y;
    Gestures gestures(Parameter(bend));
    Drag(middle(stretch), {0.0f, -40.0f});
    EXPECT_LT(middle(stretch).y, before - 10.0f) << bend;
    EXPECT_EQ(gestures.ended, 1);
    Drag(middle(stretch), {0.0f, 80.0f});
    EXPECT_GT(middle(stretch).y, before + 10.0f) << bend;
  }
}

TEST_F(SceneTest, ADoubleClickPutsACornerBack) {
  const auto& ids = id::kEnvelope[0];
  Set(ids.decay, 2.0f);
  Set(ids.sustain, 0.9f);
  scene->mouseDoubleClick(Mouse(*scene, scene->SpotOf(2)));
  EXPECT_EQ(Parameter(ids.decay).getValue(), Parameter(ids.decay).getDefaultValue());
  EXPECT_EQ(Parameter(ids.sustain).getValue(), Parameter(ids.sustain).getDefaultValue());
}

TEST_F(SceneTest, AnAdsrTakesNoPoints) {
  const auto before = Drawn(0);
  Click(scene->Spot(0.9f, 0.9f));
  EXPECT_EQ(Drawn(0), before);
  EXPECT_FALSE(scene->Drawable());
}

TEST_F(SceneTest, ACustomShapeTakesAPointWhereItIsClicked) {
  Set(id::kEnvelope[0].shape, 1.0f);
  ASSERT_TRUE(scene->Drawable());
  EXPECT_EQ(scene->Shown(), FreshShapes()[0]);
  Click(scene->Spot(0.7f, 0.8f));
  const auto shape = Drawn(0);
  ASSERT_EQ(shape.size(), FreshShapes()[0].size() + 1);
  EXPECT_NEAR(shape[3].x, 0.7f, 1e-3f);
  EXPECT_NEAR(shape[3].y, 0.8f, 1e-3f);
  EXPECT_EQ(shape.hold(), 2) << "A new point isn't where it holds";
  EXPECT_EQ(scene->Shown(), shape);
}

TEST_F(SceneTest, ADragMovesAPointBetweenItsNeighbours) {
  Set(id::kEnvelope[0].shape, 1.0f);
  Drag(scene->SpotOf(2), scene->Spot(0.6f, 0.2f) - scene->SpotOf(2));
  EXPECT_NEAR(Drawn(0)[2].x, 0.6f, 1e-3f);
  EXPECT_NEAR(Drawn(0)[2].y, 0.2f, 1e-3f);
  EXPECT_EQ(Drawn(0).hold(), 2) << "Moving it leaves the hold where it was";
  Drag(scene->SpotOf(2), {-2.0f * scene->Plot().getWidth(), 0.0f});
  EXPECT_EQ(Drawn(0)[2].x, Drawn(0)[1].x);
  EXPECT_EQ(Drawn(0).size(), FreshShapes()[0].size());
}

TEST_F(SceneTest, AClickOnAPointOfAnEnvelopeHoldsThere) {
  Set(id::kEnvelope[0].shape, 1.0f);
  Click(scene->SpotOf(1));
  EXPECT_EQ(Drawn(0).hold(), 1);
  Click(scene->SpotOf(1));
  EXPECT_EQ(Drawn(0).hold(), Shape::kNone);
  EXPECT_EQ(Drawn(0).size(), FreshShapes()[0].size());
}

TEST_F(SceneTest, AnLfoHoldsNowhere) {
  Pick(kLfo1);
  Set(id::kLfo[0].shape, static_cast<float>(Wave::kCustom));
  ASSERT_TRUE(scene->Drawable());
  Click(scene->SpotOf(1));
  EXPECT_EQ(Drawn(kLfo1), FreshShapes()[kLfo1]);
}

TEST_F(SceneTest, ADoubleClickDropsAPoint) {
  Set(id::kEnvelope[0].shape, 1.0f);
  DoubleClick(scene->SpotOf(1));
  EXPECT_EQ(Drawn(0).size(), FreshShapes()[0].size() - 1);
  EXPECT_EQ(Drawn(0)[1], FreshShapes()[0][2]);
}

// The clicks that make up a double click each did something first.
TEST_F(SceneTest, ADoubleClickLeavesTheHoldWhereItWas) {
  Set(id::kEnvelope[0].shape, 1.0f);
  ASSERT_EQ(Drawn(0).hold(), 2);
  DoubleClick(scene->SpotOf(1));
  ASSERT_EQ(Drawn(0).size(), FreshShapes()[0].size() - 1);
  EXPECT_EQ(Drawn(0).hold(), 1) << "The same point, one place down";
}

TEST_F(SceneTest, ADoubleClickOnNothingChangesNothing) {
  Set(id::kEnvelope[0].shape, 1.0f);
  DoubleClick(scene->Spot(0.7f, 0.8f));
  EXPECT_EQ(Drawn(0), FreshShapes()[0]);
}

TEST_F(SceneTest, ADoubleClickPutsAnAdsrsSlopeBack) {
  const auto& ids = id::kEnvelope[0];
  for (const char* time : {ids.attack, ids.decay, ids.release}) Set(time, 1.0f);
  Set(ids.decay_bend, 0.7f);
  const float x = 0.5f * (scene->Shown()[1].x + scene->Shown()[2].x);
  DoubleClick(scene->Spot(x, scene->Shown().At(x)));
  EXPECT_EQ(Parameter(ids.decay_bend).getValue(), Parameter(ids.decay_bend).getDefaultValue());
  EXPECT_EQ(Value(ids.decay), 1.0f);
}

TEST_F(SceneTest, AFullShapeTakesNoMore) {
  Pick(kLfo1);
  Set(id::kLfo[0].shape, static_cast<float>(Wave::kCustom));
  for (int i = 1; i < 60; ++i)
    Click(scene->Spot(static_cast<float>(i) / 60.0f, i % 2 == 0 ? 0.2f : 0.8f));
  EXPECT_EQ(Drawn(kLfo1).size(), Shape::kMost);
  const auto full = Drawn(kLfo1);
  Click(scene->Spot(0.995f, 0.5f));
  EXPECT_EQ(Drawn(kLfo1), full);
}

TEST_F(SceneTest, AFullShapeSaysThatItIs) {
  Pick(kLfo1);
  Set(id::kLfo[0].shape, static_cast<float>(Wave::kCustom));
  for (int i = 1; i < 60; ++i)
    Click(scene->Spot(static_cast<float>(i) / 60.0f, i % 2 == 0 ? 0.2f : 0.8f));
  juce::String said;
  scene->on_hint = [&](const juce::String& text) { said = text; };
  scene->mouseMove(Mouse(*scene, scene->Spot(0.995f, 0.5f)));
  EXPECT_TRUE(said.contains("48")) << said;
}

// A project or a preset can bring another between two frames.
TEST_F(SceneTest, AClickAddsToTheShapeAsItIsNow) {
  Set(id::kEnvelope[0].shape, 1.0f);
  Shapes shapes = FreshShapes();
  shapes[0] = Shape({{0.0f, 1.0f}, {1.0f, 1.0f}});
  dynamic_cast<audio::Plugin&>(*plugin).presets().Attach({"shapes", Written(shapes)});
  Click(scene->Spot(0.5f, 0.5f));
  ASSERT_EQ(Drawn(0).size(), 3);
  EXPECT_EQ(Drawn(0)[0].y, 1.0f);
  EXPECT_NEAR(Drawn(0)[1].y, 0.5f, 1e-3f);
}

TEST_F(SceneTest, ADragOnAStretchBendsIt) {
  Pick(kLfo1);
  Set(id::kLfo[0].shape, static_cast<float>(Wave::kCustom));
  const auto middle = scene->Spot(0.25f, 0.5f);
  Drag(middle, {0.0f, -0.25f * scene->Plot().getHeight()});
  EXPECT_NEAR(Drawn(kLfo1)[0].bend, -0.5f, 0.01f);
  EXPECT_GT(Drawn(kLfo1).At(0.25f), 0.6f);
  EXPECT_EQ(Drawn(kLfo1).size(), 3);
  scene->mouseDoubleClick(Mouse(*scene, scene->Spot(0.25f, Drawn(kLfo1).At(0.25f))));
  EXPECT_EQ(Drawn(kLfo1)[0].bend, 0.0f);
}

TEST_F(SceneTest, WithShiftADragDraws) {
  Pick(kLfo1);
  Set(id::kLfo[0].shape, static_cast<float>(Wave::kCustom));
  Drag(scene->Spot(0.25f, 0.9f), scene->Spot(0.75f, 0.1f) - scene->Spot(0.25f, 0.9f), true);
  const auto shape = Drawn(kLfo1);
  EXPECT_GT(shape.size(), 10);
  for (float x : {0.25f, 0.5f, 0.75f}) EXPECT_NEAR(shape.At(x), 0.9f - 1.6f * (x - 0.25f), 0.03f);
}

TEST_F(SceneTest, AnLfoWithNothingToDrawLeavesTheMouseAlone) {
  Pick(kLfo1);
  for (const Wave wave : {Wave::kSine, Wave::kPerlin}) {
    Set(id::kLfo[0].shape, static_cast<float>(wave));
    Drag(scene->Spot(0.3f, 0.3f), {40.0f, 40.0f});
    Drag(scene->Spot(0.3f, 0.3f), {40.0f, 40.0f}, true);
    EXPECT_EQ(Drawn(kLfo1), FreshShapes()[kLfo1]);
  }
}

TEST_F(SceneTest, EachOutputsShapeIsItsOwn) {
  for (size_t i = 0; i < kEnvelopes; ++i) {
    Pick(i);
    Set(id::kEnvelope[i].shape, 1.0f);
    Click(scene->Spot(0.8f, 0.1f * static_cast<float>(i + 1)));
  }
  for (size_t i = 0; i < kEnvelopes; ++i)
    EXPECT_NEAR(Drawn(i)[3].y, 0.1f * static_cast<float>(i + 1), 1e-3f);
}

TEST_F(SceneTest, TheLightGoesAlongAnEnvelopeAndWaitsWhereItHolds) {
  Play(2);
  EXPECT_FALSE(scene->Light().has_value()) << "At rest";
  const auto note = juce::MidiMessage::noteOn(1, 60, juce::uint8{100});
  Play(1, &note);
  ASSERT_TRUE(scene->Light().has_value());
  float last = scene->Light()->x;
  for (int frame = 0; frame < 5; ++frame) {
    Play(1);
    EXPECT_GT(scene->Light()->x, last);
    last = scene->Light()->x;
  }
  Play(60);
  EXPECT_LT(scene->Light()->getDistanceFrom(scene->SpotOf(3)), 1.0f) << "Where the key comes up";
  const auto off = juce::MidiMessage::noteOff(1, 60);
  Play(3, &off);
  EXPECT_GT(scene->Light()->x, scene->SpotOf(3).x);
  Play(60);
  EXPECT_FALSE(scene->Light().has_value());
}

TEST_F(SceneTest, TheLightGoesRoundWithAnLfo) {
  Pick(kLfo1);
  Set(id::kLfo[0].rate, 1.0f);
  Play(1);
  const float start = scene->Light()->x;
  Play(15);
  EXPECT_NEAR(scene->Light()->x - start, 0.5f * scene->Plot().getWidth(), 2.0f);
  // On the wave as it is drawn.
  const float phase = scene->PlaceOf(*scene->Light()).x;
  EXPECT_NEAR(scene->PlaceOf(*scene->Light()).y,
              0.5f + 0.5f * std::sin(juce::MathConstants<float>::twoPi * phase), 0.03f);
  Set(id::kLfo[0].shape, static_cast<float>(Wave::kWalk));
  EXPECT_FALSE(scene->Light().has_value()) << "It shows where it has been instead";
}

TEST_F(SceneTest, TheLightStaysWhereAnLfoThatPlaysOnceStops) {
  Pick(kLfo1);
  Set(id::kLfo[0].shape, static_cast<float>(Wave::kSawUp));
  Set(id::kLfo[0].run, static_cast<float>(audio::LfoRun::kOnce));
  Set(id::kLfo[0].rate, 2.0f);
  const auto at_the_end = [&] {
    const auto light = scene->PlaceOf(*scene->Light());
    EXPECT_NEAR(light.x, 1.0f, 0.01f);
    EXPECT_NEAR(light.y, 1.0f, 0.02f) << "The top of the saw, not where the next would start";
  };
  Play(2);
  at_the_end();
  const auto note = juce::MidiMessage::noteOn(1, 60, juce::uint8{100});
  Play(8, &note);
  EXPECT_NEAR(scene->PlaceOf(*scene->Light()).x, 8.0f / 15.0f, 0.02f);
  EXPECT_NEAR(scene->PlaceOf(*scene->Light()).y, 8.0f / 15.0f, 0.02f);
  Play(30);
  at_the_end();
}

TEST_F(SceneTest, ATileShowsItsOwnOutput) {
  for (size_t i = 1; i < kEnvelopes; ++i) Set(id::kEnvelope[i].amount, 0.0f);
  for (const auto& ids : id::kLfo) Set(ids.amount, 0.0f);
  Play(130);
  const auto at_rest = Picture(*scene);
  const auto note = juce::MidiMessage::noteOn(1, 60, juce::uint8{100});
  Play(20, &note);
  const auto struck = Picture(*scene);
  for (size_t i = 0; i < kOutputs; ++i) EXPECT_EQ(SameTile(i, at_rest, struck), i != 0) << i;
  Set(id::kLfo[2].amount, 1.0f);
  Play(20);
  const auto swinging = Picture(*scene);
  for (size_t i = 1; i < kOutputs; ++i)
    EXPECT_EQ(SameTile(i, at_rest, swinging), i != kLfo1 + 2) << i;
}

// One that goes both ways rests in the middle of its tile, and one that goes one way at the bottom.
TEST_F(SceneTest, AnLfoAtRestIsDrawnWhereItsPolarityPutsNothing) {
  for (const auto& ids : id::kEnvelope) Set(ids.amount, 0.0f);
  for (const auto& ids : id::kLfo) Set(ids.amount, 0.0f);
  Play(130);
  const auto both_ways = Picture(*scene);
  Set(id::kLfo[1].polarity, 1.0f);
  Play(20);
  const auto one_way = Picture(*scene);
  for (size_t i = 0; i < kOutputs; ++i)
    EXPECT_EQ(SameTile(i, both_ways, one_way), i != kLfo1 + 1) << i;
}

TEST_F(SceneTest, NothingIsDrawnAgainUntilSomethingMoves) {
  for (const auto& ids : id::kLfo) Set(ids.amount, 0.0f);
  Play(130);
  const auto areas = std::make_shared<audio::testing::RepaintRecorder::Areas>();
  scene->setCachedComponentImage(
      new audio::testing::RepaintRecorder(scene->getLocalBounds(), areas));
  areas->clear();  // Being given one repaints it.
  Play(5);
  EXPECT_TRUE(areas->isEmpty());
  Set(id::kLfo[0].amount, 0.5f);
  Play(2);
  EXPECT_FALSE(areas->isEmpty());
  scene->setCachedComponentImage(nullptr);
}

TEST_F(SceneTest, ACustomEnvelopeHasNoUseForTheAdsrNorAnAdsrForTheLength) {
  const auto& ids = id::kEnvelope[0];
  EXPECT_TRUE(InUse(ids.attack));
  EXPECT_TRUE(InUse(ids.release_bend));
  EXPECT_FALSE(InUse(ids.length));
  Set(ids.shape, 1.0f);
  for (const char* id : {ids.attack, ids.decay, ids.sustain, ids.release, ids.attack_bend,
                         ids.decay_bend, ids.release_bend})
    EXPECT_FALSE(InUse(id)) << id;
  EXPECT_TRUE(InUse(ids.length));
  EXPECT_TRUE(InUse(id::kEnvelope[1].attack)) << "The next envelope is still an ADSR";
}

TEST_F(SceneTest, ASyncedLfoHasNoUseForItsRate) {
  EXPECT_TRUE(InUse(id::kLfo[0].rate));
  Set(id::kLfo[0].sync, 8.0f);
  EXPECT_FALSE(InUse(id::kLfo[0].rate));
  EXPECT_TRUE(InUse(id::kLfo[1].rate));
}

TEST_F(SceneTest, TheHintSaysWhatTheMouseCanDo) {
  juce::String said;
  scene->on_hint = [&](const juce::String& text) { said = text; };
  scene->mouseMove(Mouse(*scene, scene->Tile(5).getCentre()));
  EXPECT_EQ(said, "Edit LFO 2");
  scene->mouseMove(Mouse(*scene, scene->SpotOf(2)));
  EXPECT_EQ(said, "Drag for the decay and sustain");
  Set(id::kEnvelope[0].shape, 1.0f);
  scene->mouseMove(Mouse(*scene, scene->SpotOf(2)));
  EXPECT_TRUE(said.contains("click to hold there")) << said;
  scene->mouseMove(Mouse(*scene, scene->Spot(0.9f, 0.9f)));
  EXPECT_TRUE(said.contains("Shift")) << said;
  scene->mouseExit(Mouse(*scene, {}));
  EXPECT_TRUE(said.isEmpty());
}

TEST_F(SceneTest, SavesItsPictures) {
  Set(id::kLfo[1].shape, static_cast<float>(Wave::kPerlin));
  Set(id::kLfo[2].shape, static_cast<float>(Wave::kChaos));
  Set(id::kLfo[3].shape, static_cast<float>(Wave::kRandom));
  Set(id::kLfo[3].rate, 4.0f);
  Set(id::kEnvelope[1].shape, 1.0f);
  const auto note = juce::MidiMessage::noteOn(1, 60, juce::uint8{100});
  Play(40, &note);
  const auto off = juce::MidiMessage::noteOff(1, 60);
  Play(30, &off);
  Play(8, &note);
  Save("adsr");
  Pick(1);
  Drag(scene->Spot(0.55f, 0.3f), {0.0f, 0.0f});
  Drag(scene->Spot(0.7f, 0.6f), {0.0f, 0.0f});
  Play(3, &note);
  Save("custom");
  Pick(kLfo1 + 1);
  Play(2);
  Save("perlin");
  Pick(kLfo1);
  Set(id::kLfo[0].shape, static_cast<float>(Wave::kCustom));
  Drag(scene->Spot(0.1f, 0.2f), scene->Spot(0.9f, 0.9f) - scene->Spot(0.1f, 0.2f), true);
  Play(2);
  Save("drawn");
}

}  // namespace
}  // namespace multienvelope
