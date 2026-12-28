#include "domains/media/libs/audio/testing/editor_test.h"

#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <cstdlib>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "domains/media/apps/trucks/ramps.h"
#include "domains/media/libs/audio/ui/brand.h"
#include "domains/media/libs/audio/ui/controls.h"
#include "domains/media/libs/audio/ui/look.h"

namespace trucks {
namespace {

class TrucksTest : public audio::testing::EditorTest {
 protected:
  TrucksTest() { plugin->prepareToPlay(kRate, 512); }

  static constexpr int kRate = 48000;

  void Set(const char* id, float value) {
    Parameter(id).setValueNotifyingHost(Parameter(id).convertTo0to1(value));
  }
  bool InUse(const char* id) const { return Find<audio::look::Dial>(id).in_use; }
  void Play(int samples, bool hit = false) {
    juce::AudioBuffer<float> audio(2, samples);
    juce::MidiBuffer midi;
    if (hit) midi.addEvent(juce::MidiMessage::noteOn(1, 60, juce::uint8{100}), 0);
    plugin->processBlock(audio, midi);
  }
  // Which layers' cards show.
  std::vector<size_t> Shown() const {
    std::vector<size_t> cards;
    for (size_t i = 0; i < kLayers; ++i)
      if (Find(id::kLevels[i]).getParentComponent()->getParentComponent()->isVisible())
        cards.push_back(i);
    return cards;
  }
  // The other two are out of its way.
  void Alone(size_t layer) {
    for (size_t i = 0; i < kLayers; ++i) Set(id::kLevels[i], i == layer ? 1.0f : 0.0f);
  }
  void Click(size_t layer) {
    Alone(layer);
    Set(id::kContour[layer].hold, 0.5f);
    const auto at = ramps.Top(layer, 0.2f).translated(0.0f, 3.0f);
    ASSERT_TRUE(ramps.hitTest(juce::roundToInt(at.x), juce::roundToInt(at.y)));
    ramps.mouseDown(Mouse(ramps, at));
    ramps.mouseUp(Mouse(ramps, at));
  }

  Ramps& ramps = Find<Ramps>("ramps");
};

TEST_F(TrucksTest, ARampFollowsItsEnvelope) {
  Alone(kNoise);
  Set("noise_attack", 0.1f);
  Set("noise_hold", 0.2f);
  Set("noise_decay", 0.1f);
  const float floor = ramps.Top(kNoise, 0.0f).y;
  const float top = ramps.Top(kNoise, 0.28f).y;
  EXPECT_LT(top, floor - 100.0f);
  EXPECT_LT(ramps.Top(kNoise, 0.05f).y, floor - 20.0f);
  EXPECT_GT(ramps.Top(kNoise, 0.05f).y, top + 20.0f);
  EXPECT_NEAR(ramps.Top(kNoise, 0.4f).y, floor, 1.0f);
  // And the last of them comes after the others, all in the window.
  EXPECT_LT(ramps.Top(kNoise, 0.1f).x, ramps.Top(kNoise, 0.2f).x);
  EXPECT_LT(ramps.Top(kNoise, ramps.seconds()).x, static_cast<float>(ramps.getWidth()));
}

TEST_F(TrucksTest, ALouderLayerHasAHigherRamp) {
  Set("metal_hold", 0.1f);
  Set("metal_level", 0.3f);
  const float low = ramps.Top(kMetal, 0.05f).y;
  Set("metal_level", 0.9f);
  EXPECT_LT(ramps.Top(kMetal, 0.05f).y, low - 50.0f);
}

TEST_F(TrucksTest, TheFloorIsJustLongEnough) {
  Alone(kBoom);
  float before = 0.0f;
  for (float decay : {0.05f, 0.2f, 1.0f, 3.0f, 9.0f}) {
    Set("boom_decay", decay);
    EXPECT_GT(ramps.seconds(), 1.05f * decay);
    EXPECT_LT(ramps.seconds(), 2.5f * decay);
    EXPECT_GT(ramps.seconds(), before);
    before = ramps.seconds();
  }
}

TEST_F(TrucksTest, EveryEnvelopeKnobChangesThePicture) {
  for (const auto& ids : {id::kContour[0], id::kContour[1], id::kContour[2], id::kSpare}) {
    Set(ids.hits, 3.0f);
    Set(ids.gap, 0.05f);
    Set(ids.bounce, 0.7f);
    for (const char* id :
         {ids.attack, ids.hold, ids.decay, ids.curve, ids.hits, ids.gap, ids.bounce}) {
      const auto before = Picture(ramps);
      const float value = Parameter(id).getValue();
      Parameter(id).setValueNotifyingHost(value > 0.5f ? 0.3f : 0.8f);
      EXPECT_FALSE(Same(Picture(ramps), before)) << id;
      Parameter(id).setValueNotifyingHost(value);
    }
  }
}

TEST_F(TrucksTest, TheBoardRidesTheHitAndThenParks) {
  const auto parked = Picture(ramps);
  Play(kRate / 50, true);
  const auto riding = Picture(ramps);
  EXPECT_FALSE(Same(riding, parked));
  Play(kRate / 50);
  EXPECT_FALSE(Same(Picture(ramps), riding));
  Play(kRate);
  EXPECT_TRUE(Same(Picture(ramps), parked));
}

TEST_F(TrucksTest, TheBoardIsOnTheRampThatIsPicked) {
  Alone(kBoom);
  Set("boom_hold", 0.5f);
  const auto board = [&](size_t layer) {  // Whether there is one on top of its ramp.
    ramps.on_pick(layer);
    Play(kRate, false);
    Play(kRate / 10, true);
    const auto top = ramps.Top(layer, 0.1f).toInt();
    return Pixels(Picture(ramps).getClippedImage({top.x - 28, top.y - 18, 56, 14}),
                  juce::Colour(0xfffff3e0));
  };
  EXPECT_GT(board(kBoom), 40);
  EXPECT_GT(board(kNoise), 40);
  EXPECT_LT(ramps.Top(kBoom, 0.1f).y, ramps.Top(kNoise, 0.1f).y - 50.0f);
}

TEST_F(TrucksTest, TheBoardKeepsMovingByItself) {
  const auto repaints = [&] {
    ramps.setCachedComponentImage(nullptr);
    auto count = std::make_shared<int>(0);
    struct Counter final : juce::CachedComponentImage {
      explicit Counter(std::shared_ptr<int> to) : count(std::move(to)) {}
      void paint(juce::Graphics&) override {}
      bool invalidateAll() override { return ++*count > 0; }
      bool invalidate(const juce::Rectangle<int>&) override { return ++*count > 0; }
      void releaseResources() override {}
      const std::shared_ptr<int> count;
    };
    ramps.setCachedComponentImage(new Counter(count));
    *count = 0;  // It counts as a change itself.
    juce::Thread::sleep(60);
    juce::Timer::callPendingTimersSynchronously();
    return *count;
  };
  repaints();
  EXPECT_EQ(repaints(), 0);
  Play(kRate / 50, true);
  EXPECT_GT(repaints(), 0);
  EXPECT_EQ(repaints(), 0);
  Play(kRate / 50);
  EXPECT_GT(repaints(), 0);
  Set("noise_decay", 0.7f);
  EXPECT_GT(repaints(), 0);
}

TEST_F(TrucksTest, ALayerThatIsOffIsOnlyAnOutline) {
  const auto step = [&] {  // In colour, from over the top of it to under.
    const auto top = ramps.Top(kBoom, 0.2f).toInt();
    const auto picture = Picture(ramps);
    const auto over = picture.getPixelAt(top.x, top.y - 12),
               under = picture.getPixelAt(top.x, top.y + 12);
    return std::abs(over.getRed() - under.getRed()) + std::abs(over.getGreen() - under.getGreen()) +
           std::abs(over.getBlue() - under.getBlue());
  };
  Set("noise_level", 0.0f);
  Set("metal_level", 0.0f);
  Set("boom_hold", 0.5f);
  Set("noise_decay", 0.01f);
  Set("metal_decay", 0.01f);
  EXPECT_LT(step(), 25);
  Set("env_boom_level", 0.8f);  // Now it might be heard.
  EXPECT_GT(step(), 60);
}

// The one whose top is just above it.
TEST_F(TrucksTest, AMouseOverTwoRampsIsOnTheLower) {
  Set("noise_hold", 0.5f);
  Set("noise_level", 0.4f);
  Set("metal_hold", 0.5f);
  Set("metal_level", 0.9f);
  const auto under = [&](size_t layer) {
    return ramps.LayerAt(ramps.Top(layer, 0.2f).translated(0.0f, 5.0f).toInt());
  };
  EXPECT_EQ(under(kNoise), kNoise);
  EXPECT_EQ(under(kMetal), kMetal);
  EXPECT_EQ(ramps.LayerAt(ramps.Top(kMetal, 0.2f).translated(0.0f, -20.0f).toInt()), std::nullopt);
}

TEST_F(TrucksTest, ClickingTwoRampsThatCoincideTakesTurns) {
  Set("metal_level", Value("noise_level"));
  const auto at = ramps.Top(kNoise, 0.05f).translated(0.0f, 3.0f);
  ramps.mouseMove(Mouse(ramps, at));
  for (size_t expected : {kMetal, kNoise, kMetal}) {
    EXPECT_TRUE(Find<juce::Label>("hint").getText().startsWith(kLayerNames[expected]));
    ramps.mouseDown(Mouse(ramps, at));
    EXPECT_EQ(Shown(), std::vector<size_t>{expected});
  }
}

TEST_F(TrucksTest, TheHintSaysWhichRampTheMouseIsOver) {
  Alone(kBoom);
  auto& hint = Find<juce::Label>("hint");
  const auto before = hint.getText();
  ramps.mouseMove(Mouse(ramps, ramps.Top(kBoom, 0.1f).translated(0.0f, 3.0f)));
  EXPECT_TRUE(hint.getText().startsWith("Boom")) << hint.getText();
  ramps.mouseMove(Mouse(ramps, ramps.Top(kBoom, 0.1f).translated(0.0f, -40.0f)));
  EXPECT_EQ(hint.getText(), before);
  ramps.mouseMove(Mouse(ramps, ramps.Top(kBoom, 0.1f).translated(0.0f, 3.0f)));
  ramps.mouseExit(Mouse(ramps, {}));
  EXPECT_EQ(hint.getText(), before);
}

TEST_F(TrucksTest, ClickingARampShowsItsCardAlone) {
  EXPECT_EQ(Shown(), std::vector<size_t>{kNoise});
  for (size_t layer : {kBoom, kNoise, kMetal}) {
    Click(layer);
    EXPECT_EQ(Shown(), std::vector<size_t>{layer});
  }
}

TEST_F(TrucksTest, EveryLayerCanBePickedWithoutTheRamps) {
  for (size_t to : {kBoom, kNoise, kMetal}) {
    const auto before = Picture(ramps);
    auto& card = *Find(id::kLevels[Shown().front()]).getParentComponent()->getParentComponent();
    const juce::String name(kLayerNames[to]);
    auto& key = dynamic_cast<juce::Button&>(*card.findChildWithID("layer " + name));
    EXPECT_EQ(key.getButtonText(), "Edit " + name);
    key.onClick();
    EXPECT_EQ(Shown(), std::vector<size_t>{to});
    EXPECT_FALSE(Same(Picture(ramps), before));
  }
}

// Its knobs have light under them, which the panel draws.
TEST_F(TrucksTest, ACardThatIsHiddenGivesNoLight) {
  const auto area = Find("noise_gap").getParentComponent()->getParentComponent()->getBounds();
  const auto card = [&] { return Picture(*editor).getClippedImage(area).createCopy(); };
  const auto before = card();
  Set("metal_hits", 4.0f);  // Which lights two more.
  EXPECT_TRUE(InUse("metal_gap"));
  EXPECT_TRUE(Same(card(), before));
  Set("noise_hits", 4.0f);
  EXPECT_FALSE(Same(card(), before));
}

TEST_F(TrucksTest, ReopeningTheWindowShowsTheSameLayer) {
  Click(kBoom);
  Close();
  editor.reset(plugin->createEditorAndMakeActive());
  EXPECT_EQ(Shown(), std::vector<size_t>{kBoom});
}

TEST_F(TrucksTest, DraggingASourceOverARampShowsItsCard) {
  Alone(kBoom);
  Set("boom_hold", 0.5f);
  auto& handle = Find("Envelope source");
  const auto over = [&](juce::Component& target, juce::Point<float> at) {
    return Mouse(handle, handle.getLocalPoint(&target, at));
  };
  handle.mouseDown(Mouse(handle, {4.0f, 4.0f}));
  handle.mouseDrag(over(ramps, ramps.Top(kBoom, 0.2f).translated(0.0f, 3.0f)));
  EXPECT_EQ(Shown(), std::vector<size_t>{kBoom});
  auto& pitch = Find("boom_pitch");
  const auto end = over(pitch, pitch.getLocalBounds().toFloat().getCentre());
  handle.mouseDrag(end);
  handle.mouseUp(end);
  EXPECT_NEAR(Value("env_boom_pitch"), 1.0f, 1e-3f);
}

// For a layer whose ramp is under another.
TEST_F(TrucksTest, DraggingASourceOverAKeyShowsItsCard) {
  editor->setVisible(true);  // As a host does. Nothing is under a mouse otherwise.
  auto& handle = Find("LFO source");
  auto* const there = Find("noise_level")
                          .getParentComponent()
                          ->getParentComponent()
                          ->findChildWithID("layer Metal");
  ASSERT_NE(there, nullptr);
  auto& key = *there;
  handle.mouseDown(Mouse(handle, {4.0f, 4.0f}));
  handle.mouseDrag(
      Mouse(handle, handle.getLocalPoint(&key, key.getLocalBounds().toFloat().getCentre())));
  EXPECT_EQ(Shown(), std::vector<size_t>{kMetal});
}

TEST_F(TrucksTest, EverySourceCanBeDropped) {
  for (const auto& [source, id] :
       {std::pair{"Envelope", "env_noise_cutoff"}, std::pair{"LFO", "lfo_noise_cutoff"},
        std::pair{"Velocity", "velocity_noise_cutoff"}}) {
    EXPECT_EQ(Value(id), 0.0f);
    DragSource(source, Find("noise_cutoff"));
    EXPECT_GT(Value(id), 0.5f) << source;
  }
}

TEST_F(TrucksTest, OneHitHasNoGap) {
  for (const auto& ids : {id::kContour[0], id::kContour[1], id::kContour[2], id::kSpare}) {
    EXPECT_FALSE(InUse(ids.gap)) << ids.gap;
    EXPECT_FALSE(InUse(ids.bounce)) << ids.bounce;
    Set(ids.hits, 2.0f);
    EXPECT_TRUE(InUse(ids.gap)) << ids.gap;
    EXPECT_TRUE(InUse(ids.bounce)) << ids.bounce;
  }
}

TEST_F(TrucksTest, TheShellGoesGrayWithNoneOfItInTheMix) {
  EXPECT_FALSE(InUse("shell_ring") || InUse("shell_pitch"));
  Set("shell_mix", 0.2f);
  EXPECT_TRUE(InUse("shell_ring") && InUse("shell_pitch"));
  Set("shell_mix", 0.0f);
  EXPECT_FALSE(InUse("shell_ring"));
  Set("velocity_shell_mix", 0.5f);
  EXPECT_TRUE(InUse("shell_ring"));
}

TEST_F(TrucksTest, ItsMarkIsABoardOnTwoMoons) {
  const auto mark = Picture(Find("brand"), 2.0f).getClippedImage(audio::Brand::Mark() * 2);
  EXPECT_EQ(Pieces(mark), 3);
  const int half = mark.getHeight() / 2;
  EXPECT_EQ(Pieces(mark.getClippedImage({0, half, mark.getWidth(), half})), 2);
}

// For looking at, and for README.md.
TEST_F(TrucksTest, Pictures) {
  const char* const dir = std::getenv("TEST_UNDECLARED_OUTPUTS_DIR");
  if (dir == nullptr) GTEST_SKIP();
  const auto save = [&](const juce::String& name) {
    juce::FileOutputStream out(juce::File(dir).getChildFile(name + ".png"));
    EXPECT_TRUE(juce::PNGImageFormat().writeImageToStream(Picture(*editor, 2.0f), out));
  };
  save("initial");
  Set("noise_hits", 5.0f);
  Set("noise_gap", 0.16f);
  Set("noise_bounce", 0.75f);
  Set("noise_decay", 0.09f);
  Set("noise_level", 0.7f);
  Set("noise_type", 2.0f);
  Set("noise_cutoff", 1800.0f);
  Set("noise_grain", 4000.0f);
  Set("metal_level", 0.4f);
  Set("metal_attack", 0.02f);
  Set("metal_decay", 0.9f);
  Set("metal_curve", 0.3f);
  Set("boom_level", 0.85f);
  Set("boom_decay", 0.6f);
  Set("boom_curve", -0.3f);
  Set("envelope_attack", 0.15f);
  Set("envelope_decay", 0.7f);
  Set("shell_mix", 0.35f);
  Set("shell_material", 2.0f);
  Set("drive", 8.0f);
  Set("width", 0.6f);
  DragSource("Envelope", Find("noise_cutoff"));
  DragSource("LFO", Find("noise_grain"));
  DragSource("Velocity", Find("noise_level"));
  DragSource("Velocity", Find("drive"));
  Play(kRate / 5, true);
  save("playing");
  for (size_t layer : {kMetal, kBoom}) {
    Find("layer " + juce::String(kLayerNames[layer]));
    ramps.on_pick(layer);
    save(kLayerNames[layer]);
  }
}

}  // namespace
}  // namespace trucks
