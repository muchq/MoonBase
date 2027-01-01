#include "domains/media/apps/multienvelope/drawn.h"

#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <memory>

#include "domains/media/libs/audio/plugin/plugin.h"

namespace multienvelope {
namespace {

void ExpectAShape(const Shape& shape) {
  ASSERT_GE(shape.size(), 2);
  ASSERT_LE(shape.size(), Shape::kMost);
  EXPECT_EQ(shape[0].x, 0.0f);
  EXPECT_EQ(shape[shape.size() - 1].x, 1.0f);
  for (int i = 0; i < shape.size(); ++i) {
    EXPECT_TRUE(shape[i].y >= 0.0f && shape[i].y <= 1.0f);
    EXPECT_TRUE(shape[i].bend >= -1.0f && shape[i].bend <= 1.0f);
    if (i > 0) EXPECT_GE(shape[i].x, shape[i - 1].x);
  }
  EXPECT_TRUE(shape.hold() == Shape::kNone ||
              (shape.hold() > 0 && shape.hold() < shape.size() - 1));
}

TEST(ShapesAsText, ComeBackAsTheyWere) {
  Shapes shapes = FreshShapes();
  shapes[1] = Shape({{0.0f, 0.25f, 0.5f}, {0.125f, 1.0f, -1.0f}, {0.5f, 0.75f}, {1.0f, 0.5f}}, 1);
  shapes[6] = Shape({{0.0f, 1.0f}, {1.0f, 1.0f}});
  for (int i = 0; i < 40; ++i) shapes[7].Add(static_cast<float>(i) / 40.0f, 0.3f);
  EXPECT_EQ(Read(Written(shapes)), shapes);
}

TEST(ShapesAsText, AreTheSameTextOnceRead) {
  Shapes shapes = FreshShapes();
  shapes[0].Add(1.0f / 3.0f, 2.0f / 3.0f);
  const auto text = Written(shapes);
  EXPECT_EQ(Written(Read(text)), text);
}

TEST(ShapesAsText, NoTextIsFreshShapes) {
  EXPECT_EQ(Read(""), FreshShapes());
  EXPECT_EQ(FreshShapes()[0].hold(), 2);
  EXPECT_EQ(FreshShapes()[kEnvelopes].hold(), Shape::kNone);
}

TEST(ShapesAsText, TooFewLeaveTheRestFresh) {
  const auto read = Read("-1;0,1,0;1,1,0");
  EXPECT_EQ(read[0], Shape({{0.0f, 1.0f}, {1.0f, 1.0f}}));
  for (size_t i = 1; i < kOutputs; ++i) EXPECT_EQ(read[i], FreshShapes()[i]);
}

TEST(ShapesAsText, AnyTextIsShapes) {
  juce::String long_one = "1";
  for (int i = 0; i < 500; ++i) long_one << ";0.5,0.5,0";
  for (const juce::String& text :
       {juce::String("|||||||||||||||"), juce::String(";;;;|;,,,;,,|9;nan,inf,-inf;1e30,-1e30,7"),
        juce::String("not shapes at all"), juce::String("3;1,1,1;0,0,0;0.5,2,-9"),
        juce::String("-7;0,0,0;1,1,0|99;0,0,0;1,1,0"), long_one,
        juce::String(juce::CharPointer_UTF8("0;\xe2\x98\xbe,\xe2\x98\xbe|\xe2\x98\xbe"))}) {
    SCOPED_TRACE(text.substring(0, 40).toStdString());
    for (const auto& shape : Read(text)) {
      ExpectAShape(shape);
      for (float x : {0.0f, 0.3f, 1.0f}) EXPECT_TRUE(std::isfinite(shape.At(x)));
    }
  }
}

// Something for Presets to keep sounds of.
class Host final : public audio::Plugin {
 public:
  Host() : Plugin(BusesProperties(), "DrawnTest", {}, Sounds()) {}
  static const std::vector<audio::FactorySound>& Sounds() {
    static const std::vector<audio::FactorySound> kSounds{{"Init", {}}};
    return kSounds;
  }
  void prepareToPlay(double, int) override {}
  void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
  double getTailLengthSeconds() const override { return 0.0; }
  bool acceptsMidi() const override { return false; }
  juce::AudioProcessorEditor* createEditor() override { return nullptr; }
};

class DrawnTest : public ::testing::Test {
 protected:
  static Shape Flat(float level) { return Shape({{0.0f, level}, {1.0f, level}}); }

  juce::ScopedJuceInitialiser_GUI juce_;
  Host host;
  Drawn drawn{host.presets()};
};

TEST_F(DrawnTest, StartsFresh) { EXPECT_EQ(drawn.All(), FreshShapes()); }

TEST_F(DrawnTest, AShapeSetIsThereForBothThreads) {
  Shapes played;
  int seen = 0;
  drawn.Take(played, seen);
  EXPECT_EQ(played, FreshShapes());
  drawn.Set(5, Flat(0.5f));
  EXPECT_EQ(drawn.All()[5], Flat(0.5f));
  drawn.Take(played, seen);
  EXPECT_EQ(played[5], Flat(0.5f));
  const int last = seen;
  drawn.Take(played, seen);
  EXPECT_EQ(seen, last);
}

TEST_F(DrawnTest, AProjectBringsThemBack) {
  drawn.Set(0, Flat(0.25f));
  drawn.Set(7, Flat(0.75f));
  juce::MemoryBlock saved;
  host.getStateInformation(saved);

  Host other;
  Drawn reopened(other.presets());
  other.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
  EXPECT_EQ(reopened.All(), drawn.All());
  EXPECT_EQ(reopened.All()[7], Flat(0.75f));
}

TEST_F(DrawnTest, AProjectSavedWithNoneDrawnClearsThem) {
  juce::MemoryBlock fresh;
  host.getStateInformation(fresh);
  drawn.Set(2, Flat(1.0f));
  host.setStateInformation(fresh.getData(), static_cast<int>(fresh.getSize()));
  EXPECT_EQ(drawn.All(), FreshShapes());
}

TEST_F(DrawnTest, ABuiltInSoundLeavesThemAlone) {
  drawn.Set(2, Flat(1.0f));
  ASSERT_TRUE(host.presets().Load({"Init", true}));
  EXPECT_EQ(drawn.All()[2], Flat(1.0f));
}


TEST(DrawnLifetime, OnceItIsGoneNothingTellsIt) {
  juce::ScopedJuceInitialiser_GUI juce;
  Host host;
  { Drawn drawn(host.presets()); }
  host.presets().Attach({"shapes", Written(FreshShapes())});
  EXPECT_EQ(Read(host.presets().attachment().data), FreshShapes());
}

}  // namespace
}  // namespace multienvelope
