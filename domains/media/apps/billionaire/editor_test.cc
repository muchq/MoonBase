#include "domains/media/libs/audio/testing/editor_test.h"

#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <map>
#include <vector>

#include "domains/media/apps/billionaire/envelope_curve.h"
#include "domains/media/apps/billionaire/scene.h"
#include "domains/media/libs/audio/ui/controls.h"
#include "domains/media/libs/audio/ui/look.h"

namespace billionaire {
namespace {

using audio::testing::EditorTest;

TEST(ChartTest, EveryModulatorIsToTheLeftOfWhatItModulatesAndNoTwoMeet) {
  for (const Algorithm& algorithm : kAlgorithms) {
    const auto places = Chart(algorithm);
    float top = 0.0f, bottom = 0.0f;
    for (size_t i = 0; i < kOperators; ++i) {
      EXPECT_EQ(places[i].x == 0.0f, algorithm.heard[i]) << algorithm.name << " " << i + 1;
      for (size_t to = 0; to < i; ++to) {
        if (algorithm.into[i][to]) {
          EXPECT_EQ(places[i].x, places[to].x - 1.0f) << algorithm.name << " " << i + 1;
        }
        EXPECT_GE(places[i].getDistanceFrom(places[to]), 1.0f)
            << algorithm.name << " " << to + 1 << " and " << i + 1;
      }
      top = std::min(top, places[i].y);
      bottom = std::max(bottom, places[i].y);
    }
    EXPECT_EQ(top, -bottom) << algorithm.name;
  }
}

class SceneTest : public EditorTest {
 protected:
  // How far an operator's own colour shows.
  int Shown(size_t i) const { return Pixels(Picture(scene, 2.0f), audio::look::kRust.planets[i]); }
  juce::Point<float> Place(size_t i) {
    const auto algorithm = static_cast<size_t>(juce::roundToInt(Value("algorithm")));
    return Places(kAlgorithms[algorithm], scene.getLocalBounds().toFloat())[i];
  }
  void Click(size_t i) {
    scene.mouseDown(Mouse(scene, Place(i)));
    scene.mouseUp(Mouse(scene, Place(i)));
  }

  juce::Component& scene = Find("scene");
};

TEST_F(SceneTest, ABallIsAsBigAsItsLevel) {
  for (size_t i = 0; i < kOperators; ++i) {
    auto& level = Parameter(id::kOperator[i].level);
    level.setValueNotifyingHost(0.0f);
    const int least = Shown(i);
    level.setValueNotifyingHost(1.0f);
    EXPECT_GT(Shown(i), least + 200) << i + 1;
  }
}

TEST_F(SceneTest, DraggingABallSetsItsLevelAndTheRestIsLeftAlone) {
  Parameter("algorithm").setValueNotifyingHost(7.0f / 8.0f);  // One above another.
  EXPECT_FALSE(scene.hitTest(5, 5));
  const auto first = Place(0);
  ASSERT_TRUE(scene.hitTest(juce::roundToInt(first.x), juce::roundToInt(first.y)));
  EXPECT_EQ(Value("level_1"), 1.0f);
  const float others = Value("level_2");
  const auto end = Mouse(scene, first.translated(0.0f, 80.0f));
  scene.mouseDown(Mouse(scene, first));
  scene.mouseDrag(end);
  scene.mouseUp(end);
  EXPECT_NEAR(Value("level_1"), 0.5f, 0.01f);
  EXPECT_EQ(Value("level_2"), others);
}

TEST_F(SceneTest, ClickingAnOperatorShowsItsCardAlone) {
  const auto shown = [&] {
    std::vector<size_t> cards;
    for (size_t i = 0; i < kOperators; ++i)
      if (Find(id::kOperator[i].coarse).getParentComponent()->getParentComponent()->isVisible())
        cards.push_back(i);
    return cards;
  };
  EXPECT_EQ(shown(), std::vector<size_t>{0});
  for (size_t i : {2, 1, 3, 0}) {
    const auto before = Picture(scene);
    Click(i);
    EXPECT_EQ(shown(), std::vector<size_t>{i});
    EXPECT_FALSE(Same(Picture(scene), before)) << "no ring round " << i + 1;
  }
}

TEST_F(SceneTest, TheHintSaysWhatAnOperatorUnderTheMouseDoes) {
  const auto& hint = Find<juce::Label>("hint");
  const auto rest = hint.getText();
  scene.mouseMove(Mouse(scene, Place(2)));
  EXPECT_TRUE(hint.getText().startsWith("Operator 3 ")) << hint.getText();
  scene.mouseExit(Mouse(scene, {}));
  EXPECT_EQ(hint.getText(), rest);
}

class CurveTest : public EditorTest {
 protected:
  using Handle = EnvelopeCurve::Handle;

  void Drag(Handle handle, juce::Point<float> by) {
    const auto from = curve.At(handle);
    curve.mouseDown(Mouse(curve, from));
    curve.mouseDrag(Mouse(curve, from + by));
    curve.mouseUp(Mouse(curve, from + by));
  }
  std::array<float, 4> Settings() {
    return {Value("attack_1"), Value("decay_1"), Value("sustain_1"), Value("release_1")};
  }

  EnvelopeCurve& curve = Find<EnvelopeCurve>("attack_1 curve");
};

TEST_F(CurveTest, DraggingACornerMovesItThereAndNothingElse) {
  const struct {
    Handle handle;
    juce::Point<float> by;
    std::array<bool, 4> moved;
  } drags[] = {{Handle::kAttack, {40.0f, 0.0f}, {true, false, false, false}},
               {Handle::kDecay, {30.0f, 0.0f}, {false, true, false, false}},
               {Handle::kDecay, {0.0f, -10.0f}, {false, false, true, false}},
               {Handle::kRelease, {-30.0f, 0.0f}, {false, false, false, true}}};
  for (const auto& drag : drags) {
    const auto before = Settings();
    const auto to = curve.At(drag.handle) + drag.by;
    Drag(drag.handle, drag.by);
    EXPECT_LT(curve.At(drag.handle).getDistanceFrom(to), 1.0f) << drag.handle;
    const auto after = Settings();
    for (size_t i = 0; i < before.size(); ++i)
      EXPECT_EQ(std::abs(after[i] - before[i]) > 1e-3f, drag.moved[i]) << drag.handle << " " << i;
  }
}

TEST_F(CurveTest, ACornerStopsAtTheEndOfItsTravel) {
  Drag(Handle::kDecay, {-2000.0f, -2000.0f});
  EXPECT_EQ(Parameter("decay_1").getValue(), 0.0f);
  EXPECT_EQ(Parameter("sustain_1").getValue(), 1.0f);
  for (const char* id : {"attack_1", "decay_1", "release_1"})
    Parameter(id).setValueNotifyingHost(1.0f);
  EXPECT_TRUE(curve.getLocalBounds().toFloat().contains(curve.At(Handle::kRelease)));
}

TEST_F(CurveTest, DoubleClickingACornerPutsItBack) {
  const auto before = Settings();
  for (Handle handle : {Handle::kAttack, Handle::kDecay, Handle::kRelease}) {
    Drag(handle, {25.0f, 8.0f});
    curve.mouseDoubleClick(Mouse(curve, curve.At(handle)));
    const auto after = Settings();
    for (size_t i = 0; i < before.size(); ++i) EXPECT_NEAR(after[i], before[i], 1e-3f) << handle;
  }
}

TEST_F(CurveTest, OnlyACornerTakesTheMouse) {
  const auto corner = curve.At(Handle::kDecay).roundToInt();
  EXPECT_TRUE(curve.hitTest(corner.x, corner.y));
  EXPECT_FALSE(curve.hitTest(corner.x + 30, corner.y));
}

// So that it records the drag as one move.
TEST_F(SceneTest, AHostHearsADragBeginAndEnd) {
  struct Listener final : juce::AudioProcessorParameter::Listener {
    void parameterValueChanged(int, float) override {}
    void parameterGestureChanged(int, bool starting) override { heard.push_back(starting); }
    std::vector<bool> heard;
  } listener;
  Parameter("level_1").addListener(&listener);
  Parameter("algorithm").setValueNotifyingHost(7.0f / 8.0f);
  const auto at = Mouse(scene, Place(0));
  scene.mouseDown(at);
  scene.mouseUp(at);
  Parameter("level_1").removeListener(&listener);
  EXPECT_EQ(listener.heard, (std::vector<bool>{true, false}));
}

TEST_F(SceneTest, FeedbackShowsBeforeTheFourthIsTurnedUp) {
  Parameter("level_4").setValueNotifyingHost(0.0f);
  const auto before = Picture(scene);
  Parameter("feedback").setValueNotifyingHost(0.5f);
  EXPECT_FALSE(Same(Picture(scene), before));
}

TEST_F(SceneTest, ABallShinesWhileItsEnvelopeIsOpen) {
  const auto dark = Picture(scene);
  plugin->prepareToPlay(48000, 512);
  juce::AudioBuffer<float> audio(2, 512);
  juce::MidiBuffer midi;
  midi.addEvent(juce::MidiMessage::noteOn(1, 60, juce::uint8{100}), 0);
  plugin->processBlock(audio, midi);
  EXPECT_FALSE(Same(Picture(scene), dark));
  plugin->reset();
  EXPECT_TRUE(Same(Picture(scene), dark));
}

TEST_F(SceneTest, TheWaveFollowsTheSound) {
  for (const auto& ids : id::kOperator) Parameter(ids.level).setValueNotifyingHost(0.5f);
  for (const char* id : {"ratio_2", "algorithm", "feedback", "fine_4"}) {
    const auto before = Picture(scene);
    Parameter(id).setValueNotifyingHost(0.6f);
    EXPECT_FALSE(Same(Picture(scene), before)) << id;
  }
}

TEST_F(EditorTest, TheHintNamesBothSources) {
  EXPECT_EQ(Find<juce::Label>("hint").getText(),
            "Click an operator to edit it. Drag LFO 1 or LFO 2 onto a knob to move it");
}

TEST_F(EditorTest, AnOperatorsKnobsAreTheColourOfItsBall) {
  for (size_t i = 0; i < kOperators; ++i)
    for (const char* id :
         {id::kOperator[i].coarse, id::kOperator[i].level, id::kOperator[i].release})
      EXPECT_EQ(Find<audio::look::Dial>(id).planet, audio::look::kRust.planets[i]) << id;
}

TEST_F(EditorTest, CardsLineUpInTheMiddle) {
  std::map<int, std::vector<int>> rows;  // Where each card starts, by its row's top.
  for (auto* child : editor->getChildren())
    if (dynamic_cast<audio::Section*>(child) != nullptr)
      rows[child->getY()].push_back(child->getX());
  ASSERT_EQ(rows.size(), 3u);
  rows.erase(rows.begin());  // The operators, one over another.
  const int middle = rows.begin()->second[2];
  for (const auto& [top, starts] : rows)
    EXPECT_TRUE(std::ranges::find(starts, middle) != starts.end()) << top;
}

TEST_F(SceneTest, DroppingTheLfoOnAnOperatorsLevelRoutesItAlone) {
  Click(1);
  DragSource("LFO 1", Find("level_2"));
  EXPECT_NEAR(Value("lfo_level_2"), 0.2f, 1e-3f);
  EXPECT_EQ(Value("lfo_level_1"), 0.0f);
}

TEST_F(EditorTest, TheFiltersKnobsGoGrayWithItOff) {
  const auto& cutoff = Find<audio::look::Dial>("cutoff");
  EXPECT_FALSE(cutoff.in_use);
  Parameter("filter_type").setValueNotifyingHost(1.0f);
  EXPECT_TRUE(cutoff.in_use);
}

TEST_F(EditorTest, ToneGoesGrayWithNothingToDistort) {
  const auto& tone = Find<audio::look::Dial>("tone");
  EXPECT_FALSE(tone.in_use);
  Parameter("lfo_2_distortion").setValueNotifyingHost(0.8f);
  EXPECT_TRUE(tone.in_use);
  Parameter("lfo_2_distortion").setValueNotifyingHost(0.5f);
  EXPECT_FALSE(tone.in_use);
  Parameter("distortion").setValueNotifyingHost(0.1f);
  EXPECT_TRUE(tone.in_use);
}

TEST_F(SceneTest, TheFilterIsDrawnOnlyWhenItIsOn) {
  const auto off = Picture(scene);
  Parameter("cutoff").setValueNotifyingHost(0.3f);
  EXPECT_TRUE(Same(Picture(scene), off));
  Parameter("filter_type").setValueNotifyingHost(1.0f);
  const auto on = Picture(scene);
  EXPECT_FALSE(Same(on, off));
  Parameter("cutoff").setValueNotifyingHost(0.6f);
  EXPECT_FALSE(Same(Picture(scene), on));
}

// For looking at, and for README.md.
TEST_F(EditorTest, Pictures) {
  const char* const dir = std::getenv("TEST_UNDECLARED_OUTPUTS_DIR");
  if (dir == nullptr) GTEST_SKIP();
  const auto save = [&](const juce::String& name) {
    juce::FileOutputStream out(juce::File(dir).getChildFile(name + ".png"));
    EXPECT_TRUE(juce::PNGImageFormat().writeImageToStream(Picture(*editor, 2.0f), out));
  };
  save("initial");
  const auto set = [&](const char* id, float value) {
    Parameter(id).setValueNotifyingHost(Parameter(id).convertTo0to1(value));
  };
  set("algorithm", 3.0f);
  set("ratio_1", 1.0f);
  set("ratio_2", 3.0f);
  set("level_2", 0.4f);
  set("ratio_3", 1.0f);
  set("level_3", 0.55f);
  set("ratio_4", 7.0f);
  set("level_4", 0.35f);
  set("feedback", 0.5f);
  Find("scene").mouseDown(
      Mouse(Find("scene"), Places(kAlgorithms[3], Find("scene").getLocalBounds().toFloat())[2]));
  Find("scene").mouseUp(Mouse(Find("scene"), {}));
  DragSource("LFO 1", Find("level_3"));
  DragSource("LFO 2", Find("spread"));
  DragSource("LFO 2", Find("cutoff"));
  set("wave_4", 3.0f);
  set("filter_type", 1.0f);
  set("resonance", 0.6f);
  set("filter_drive", 6.0f);
  set("shape_2", 6.0f);
  set("run", 1.0f);
  set("distortion", 0.3f);
  plugin->prepareToPlay(48000, 6000);
  juce::AudioBuffer<float> audio(2, 6000);
  juce::MidiBuffer midi;
  midi.addEvent(juce::MidiMessage::noteOn(1, 48, juce::uint8{100}), 0);
  plugin->processBlock(audio, midi);
  save("playing");
}

}  // namespace
}  // namespace billionaire
