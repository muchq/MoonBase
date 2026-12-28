#include "domains/media/libs/audio/testing/editor_test.h"

#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

#include "domains/media/apps/moonquake/editor.h"
#include "domains/media/apps/moonquake/parameters.h"
#include "domains/media/apps/moonquake/scope.h"
#include "domains/media/libs/audio/testing/contrast.h"
#include "domains/media/libs/audio/ui/controls.h"
#include "domains/media/libs/audio/ui/look.h"

namespace moonquake {
namespace {

using Point = juce::Point<float>;

constexpr int kRate = 48000;

class ScopeTest : public audio::testing::EditorTest {
 protected:
  ScopeTest() { plugin->prepareToPlay(kRate, 512); }

  void Set(const juce::String& id, float value) {
    auto& parameter = Parameter(id);
    parameter.setValueNotifyingHost(parameter.convertTo0to1(value));
  }
  std::vector<float> Hear(int samples, int note = -1, int velocity = 127) {
    juce::AudioBuffer<float> audio(2, samples);
    juce::MidiBuffer midi;
    if (note >= 0)
      midi.addEvent(juce::MidiMessage::noteOn(1, note, static_cast<juce::uint8>(velocity)), 0);
    plugin->processBlock(audio, midi);
    return {audio.getReadPointer(0), audio.getReadPointer(0) + samples};
  }
  void Drag(Point from, Point to) {
    ASSERT_TRUE(scope.hitTest(juce::roundToInt(from.x), juce::roundToInt(from.y)));
    scope.mouseDown(Mouse(scope, from));
    scope.mouseDrag(Mouse(scope, to));
  }
  juce::String Hint() const { return Find<juce::Label>("hint").getText(); }
  int Count(juce::Colour colour) { return Pixels(Picture(scope), colour); }

  Scope& scope = Find<Scope>("scope");
};

// Not a sketch of it.
TEST_F(ScopeTest, TheTraceIsTheSamplesTheHostGets) {
  for (float drive : {0.0f, 20.0f}) {
    Set(id::kDrive, drive);
    Set(id::kClick, 0.8f);
    const auto trace = scope.Trace();
    ASSERT_GT(trace.size(), 500u);
    plugin->reset();
    const auto heard = Hear(juce::roundToInt(scope.seconds() * kRate), kRoot);
    const double each = static_cast<double>(heard.size()) / static_cast<double>(trace.size());
    for (size_t i = 0; i < trace.size(); ++i) {
      // Its own samples, and the last before them, for the line to join up.
      const auto from = static_cast<size_t>(std::ceil(static_cast<double>(i) * each));
      const auto to =
          std::min(static_cast<size_t>(std::ceil(static_cast<double>(i + 1) * each)), heard.size());
      const auto [low, high] =
          std::minmax_element(heard.begin() + static_cast<int>(from == 0 ? 0 : from - 1),
                              heard.begin() + static_cast<int>(to));
      ASSERT_NEAR(trace[i].getStart(), *low, 1e-4f) << i;
      ASSERT_NEAR(trace[i].getEnd(), *high, 1e-4f) << i;
    }
  }
}

TEST_F(ScopeTest, EveryKnobChangesThePicture) {
  Hear(64, 48, 60);  // Softer than full and above the root, for Velocity and Key Track.
  Hear(2 * kRate);
  for (auto* parameter : plugin->getParameters()) {
    const auto before = Picture(scope);
    parameter->setValueNotifyingHost(parameter->getValue() > 0.5f ? 0.2f : 0.8f);
    EXPECT_FALSE(Same(Picture(scope), before)) << parameter->getName(32);
  }
}

TEST_F(ScopeTest, ThePaperIsJustLongEnough) {
  Set(id::kHold, 0.0f);
  float before = 0.0f;
  for (float decay : {0.05f, 0.2f, 0.4f, 1.0f, 3.0f}) {
    Set(id::kDecay, decay);
    EXPECT_GT(scope.seconds(), 1.1f * decay);
    EXPECT_LT(scope.seconds(), 2.5f * decay);
    EXPECT_GT(scope.seconds(), before);
    before = scope.seconds();
  }
}

TEST_F(ScopeTest, EachCornerFollowsTheMouse) {
  // Which way each can go, and what it sets.
  const std::vector<std::tuple<Scope::Corner, Point, std::vector<const char*>>> corners{
      {Scope::kDrop, {0.0f, 20.0f}, {id::kDrop}},
      {Scope::kDropBend, {0.0f, -12.0f}, {id::kDropCurve}},
      {Scope::kLanding, {30.0f, -10.0f}, {id::kDropTime, id::kTune}},
      {Scope::kPeak, {25.0f, 15.0f}, {id::kHold, id::kLevel}},
      {Scope::kDecayBend, {0.0f, 10.0f}, {id::kDecayCurve}},
      {Scope::kEnd, {-40.0f, 0.0f}, {id::kDecay}}};
  for (const auto& [corner, by, sets] : corners) {
    const auto values = [&] {
      std::vector<std::pair<juce::String, float>> all;
      for (const auto& dial : kDials) all.emplace_back(dial.id, Value(dial.id));
      return all;
    };
    const auto before = values();
    const auto from = scope.At(corner);
    Drag(from, from + by);
    EXPECT_NEAR(scope.At(corner).x, from.x + by.x, 1.0f) << corner;
    EXPECT_NEAR(scope.At(corner).y, from.y + by.y, 1.0f) << corner;
    const auto after = values();
    for (size_t i = 0; i < before.size(); ++i) {
      const bool set =
          std::ranges::any_of(sets, [&](const char* id) { return before[i].first == id; });
      EXPECT_EQ(before[i].second != after[i].second, set) << corner << " " << before[i].first;
    }
    scope.mouseUp(Mouse(scope, from + by));
    scope.mouseDoubleClick(Mouse(scope, scope.At(corner)));
    for (const char* id : sets)
      EXPECT_NEAR(Parameter(id).getValue(), Parameter(id).getDefaultValue(), 1e-4f) << id;
  }
}

TEST_F(ScopeTest, ACornerDraggedAwayStopsAtTheEndOfItsKnob) {
  for (int i = 0; i < Scope::kCorners; ++i) {
    const auto corner = static_cast<Scope::Corner>(i);
    for (const Point to : {Point(-900.0f, -900.0f), Point(4000.0f, 4000.0f)}) {
      const auto from = scope.At(corner);
      Drag(from, to);
      scope.mouseUp(Mouse(scope, to));
      for (int each = 0; each < Scope::kCorners; ++each)
        EXPECT_TRUE(
            scope.getLocalBounds().toFloat().contains(scope.At(static_cast<Scope::Corner>(each))))
            << corner << " " << each;
      scope.mouseDoubleClick(Mouse(scope, scope.At(corner)));
    }
  }
}

// Or it would jump from under the mouse.
TEST_F(ScopeTest, ThePaperKeepsStillWhileACornerIsHeld) {
  const float before = scope.seconds();
  const auto end = scope.At(Scope::kEnd);
  Drag(end, end.withX(60.0f));
  EXPECT_EQ(scope.seconds(), before);
  scope.mouseUp(Mouse(scope, end.withX(60.0f)));
  EXPECT_LT(scope.seconds(), before);
}

// What a host needs to write automation and one undo step.
TEST_F(ScopeTest, ADragIsOneGesture) {
  struct Recorder final : juce::AudioProcessorParameter::Listener {
    void parameterValueChanged(int, float) override {}
    void parameterGestureChanged(int, bool starting) override { log += starting ? '(' : ')'; }
    std::string log;
  };
  Recorder tune, time, decay;
  Parameter(id::kTune).addListener(&tune);
  Parameter(id::kDropTime).addListener(&time);
  Parameter(id::kDecay).addListener(&decay);
  const auto from = scope.At(Scope::kLanding);
  Drag(from, from.translated(10.0f, -10.0f));
  scope.mouseDrag(Mouse(scope, from.translated(20.0f, -20.0f)));
  scope.mouseUp(Mouse(scope, from.translated(20.0f, -20.0f)));
  Parameter(id::kTune).removeListener(&tune);
  Parameter(id::kDropTime).removeListener(&time);
  Parameter(id::kDecay).removeListener(&decay);
  EXPECT_EQ(tune.log, "()");
  EXPECT_EQ(time.log, "()");
  EXPECT_EQ(decay.log, "");
}

TEST_F(ScopeTest, TheHintSaysWhatACornerSets) {
  EXPECT_EQ(Hint(), "Drag the corners of the curves to shape the kick");
  scope.mouseMove(Mouse(scope, scope.At(Scope::kLanding)));
  EXPECT_TRUE(Hint().contains("Drop Time 120 ms")) << Hint();
  EXPECT_TRUE(Hint().contains("Tune 49.0 Hz G")) << Hint();
  scope.mouseExit(Mouse(scope, {}));
  EXPECT_EQ(Hint(), "Drag the corners of the curves to shape the kick");
}

TEST_F(ScopeTest, ThePictureIsOfTheLastHit) {
  const auto loudest = [&] {
    float most = 0.0f;
    for (const auto& range : scope.Trace()) most = std::max(most, range.getEnd());
    return most;
  };
  Set(id::kVelocity, 1.0f);
  const float full = loudest();
  Hear(64, kRoot, 20);
  EXPECT_LT(loudest(), 0.9f * full);
  Hear(64, kRoot, 127);
  EXPECT_EQ(loudest(), full);
}

TEST_F(ScopeTest, ALineCrossesThePaperWhileTheKickSounds) {
  const auto still = Picture(scope);
  const auto line = [&] {  // The leftmost place that isn't as it was, or -1.
    const auto now = Picture(scope);
    for (int x = 0; x < now.getWidth(); ++x)
      if (now.getPixelAt(x, 4) != still.getPixelAt(x, 4)) return x;
    return -1;
  };
  Hear(kRate / 10, kRoot);
  const int first = line();
  EXPECT_NEAR(static_cast<float>(first),
              Scope::kMargin + 0.1f / scope.seconds() * static_cast<float>(scope.Trace().size()),
              2.0f);
  Hear(kRate / 10);
  EXPECT_GT(line(), first + 20);
  Hear(kRate);
  EXPECT_EQ(line(), -1);
}

// All along, and not only at the corners.
TEST_F(ScopeTest, TheCurvesJoinTheirCorners) {
  const auto near = [&](const juce::Image& picture, Point at, juce::Colour colour) {
    const auto area = juce::Rectangle<float>(5.0f, 9.0f).withCentre(at).toNearestInt();
    return Pixels(picture.getClippedImage(area), colour) > 0;
  };
  const auto picture = Picture(scope);
  const auto between = [](Point a, Point b) { return (a + b) / 2.0f; };
  // Where each is level: at the end of one and the start of the other.
  EXPECT_TRUE(near(
      picture,
      scope.At(Scope::kLanding).withX(between(scope.At(Scope::kLanding), scope.At(Scope::kEnd)).x),
      kInks.pitch));
  EXPECT_TRUE(
      near(picture,
           scope.At(Scope::kPeak).withX(between(scope.At(Scope::kDrop), scope.At(Scope::kPeak)).x),
           kInks.loudness));
}

TEST_F(ScopeTest, TheClicksPartIsInItsOwnColour) {
  Set(id::kClick, 1.0f);
  Set(id::kClickDecay, 0.04f);
  EXPECT_GT(Count(kInks.click), 100);
  Set(id::kClick, 0.0f);
  EXPECT_EQ(Count(kInks.click), 0);
}

TEST_F(ScopeTest, ThePaperIsReadable) {
  EXPECT_GE(audio::testing::Contrast(kInks.text, kInks.paper), 4.5f);
  // The curves, over anything they cross.
  for (const auto& curve : {kInks.pitch, kInks.loudness}) {
    EXPECT_GE(audio::testing::Contrast(curve, kInks.paper), 4.5f);
    for (const auto& under : {kInks.trace, kInks.click})
      EXPECT_GE(audio::testing::Contrast(curve, under), 2.0f);
  }
}

TEST_F(ScopeTest, NoClickHasNoUseForItsToneOrDecay) {
  for (const char* id : {id::kClickTone, id::kClickDecay}) {
    auto& knob = *Find(id).getParentComponent();
    const auto blue = [&] { return Pixels(Picture(knob), Theme().blue); };
    EXPECT_GT(blue(), 50) << id;
    Set(id::kClick, 0.0f);
    EXPECT_EQ(blue(), 0) << id;
    Set(id::kClick, 0.5f);
  }
}

// For looking at, and for README.md.
TEST_F(ScopeTest, Pictures) {
  const char* const dir = std::getenv("TEST_UNDECLARED_OUTPUTS_DIR");
  if (dir == nullptr) GTEST_SKIP();
  const auto save = [&](const char* name) {
    juce::FileOutputStream out(juce::File(dir).getChildFile(name));
    EXPECT_TRUE(juce::PNGImageFormat().writeImageToStream(Picture(*editor, 2.0f), out));
  };
  save("initial.png");
  Set(id::kDrive, 18.0f);
  Set(id::kDrop, 60.0f);
  Set(id::kClick, 0.7f);
  Set(id::kClickDecay, 0.02f);
  Hear(kRate / 5, kRoot);
  scope.mouseMove(Mouse(scope, scope.At(Scope::kLanding)));
  save("driven.png");
}

}  // namespace
}  // namespace moonquake
