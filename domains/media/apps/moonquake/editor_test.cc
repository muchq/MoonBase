#include "domains/media/libs/audio/testing/editor_test.h"

#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "domains/media/apps/moonquake/editor.h"
#include "domains/media/apps/moonquake/factory_sounds.h"
#include "domains/media/apps/moonquake/parameters.h"
#include "domains/media/apps/moonquake/scope.h"
#include "domains/media/libs/audio/testing/contrast.h"
#include "domains/media/libs/audio/ui/brand.h"
#include "domains/media/libs/audio/ui/controls.h"
#include "domains/media/libs/audio/ui/look.h"

namespace moonquake {
namespace {

using Point = juce::Point<float>;

constexpr int kRate = 48000;

// JUCE makes a pen's source when a window first hears from one.
struct Penned final : juce::Component {
  struct Window final : juce::ComponentPeer {
    explicit Window(juce::Component& component) : ComponentPeer(component, 0) {}
    void* getNativeHandle() const override { return nullptr; }
    void setVisible(bool) override {}
    void setTitle(const juce::String&) override {}
    void setBounds(const juce::Rectangle<int>&, bool) override {}
    juce::Rectangle<int> getBounds() const override { return {}; }
    Point localToGlobal(Point at) override { return at; }
    Point globalToLocal(Point at) override { return at; }
    void setMinimised(bool) override {}
    bool isMinimised() const override { return false; }
    bool isShowing() const override { return false; }
    void setFullScreen(bool) override {}
    bool isFullScreen() const override { return false; }
    void setIcon(const juce::Image&) override {}
    bool contains(juce::Point<int>, bool) const override { return false; }
    OptionalBorderSize getFrameSizeIfPresent() const override { return {}; }
    juce::BorderSize<int> getFrameSize() const override { return {}; }
    bool setAlwaysOnTop(bool) override { return false; }
    void toFront(bool) override {}
    void toBehind(juce::ComponentPeer*) override {}
    bool isFocused() const override { return false; }
    void grabFocus() override {}
    void repaint(const juce::Rectangle<int>&) override {}
    void performAnyPendingRepaintsNow() override {}
    void setAlpha(float) override {}
    juce::StringArray getAvailableRenderingEngines() override { return {}; }
    void textInputRequired(juce::Point<int>, juce::TextInputTarget&) override {}
  };
  Penned() {
    Window(*this).handleMouseEvent(juce::MouseInputSource::InputSourceType::pen, {}, {}, 0.0f, 0.0f,
                                   0);
  }
};

// The gestures of a parameter, each as a pair of brackets.
struct Gestures final : juce::AudioProcessorParameter::Listener {
  explicit Gestures(juce::AudioProcessorParameter& of) : parameter(of) {
    parameter.addListener(this);
  }
  ~Gestures() override { parameter.removeListener(this); }
  void parameterValueChanged(int, float) override {}
  void parameterGestureChanged(int, bool starting) override { log += starting ? '(' : ')'; }
  juce::AudioProcessorParameter& parameter;
  std::string log;
};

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
  // The same, by a second pointer.
  static juce::MouseEvent Pen(juce::Component& component, Point at) {
    const Penned penned;
    const auto mouse = Mouse(component, at);
    for (const auto& source : juce::Desktop::getInstance().getMouseSources())
      if (source.isPen())
        return {source,
                at,
                mouse.mods,
                0.0f,
                0.0f,
                0.0f,
                0.0f,
                0.0f,
                &component,
                &component,
                mouse.eventTime,
                at,
                mouse.eventTime,
                1,
                false};
    throw std::runtime_error("no pen");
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
    // Time goes as the square of how far across it is.
    const auto first = [&](size_t i) {
      const double along = static_cast<double>(i) / static_cast<double>(trace.size());
      return static_cast<size_t>(std::ceil(along * along * static_cast<double>(heard.size())));
    };
    for (size_t i = 0; i < trace.size(); ++i) {
      // Its own samples, and the last before them, for the line to join up.
      const size_t from = first(i), to = first(i + 1);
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
  Set(id::kHarmonics, 0.5f);  // For Overtones.
  Set(id::kDipTime, 0.05f);   // For the rest of the dip.
  for (auto* parameter : plugin->getParameters()) {
    const auto before = Picture(scope);
    const float value = parameter->getValue();
    parameter->setValueNotifyingHost(value > 0.5f ? 0.2f : 0.8f);
    EXPECT_FALSE(Same(Picture(scope), before)) << parameter->getName(32);
    parameter->setValueNotifyingHost(value);
  }
}

// The front of a kick is over in a moment, and it's where most of the shaping goes.
TEST_F(ScopeTest, TheFrontOfTheKickHasRoom) {
  const auto changed = [&](const char* id, float value) {
    const auto before = scope.Trace();
    Set(id, value);
    const auto after = scope.Trace();
    int count = 0;
    for (size_t i = 0; i < before.size(); ++i)
      count += std::abs(before[i].getEnd() - after[i].getEnd()) > 0.02f ||
               std::abs(before[i].getStart() - after[i].getStart()) > 0.02f;
    return count;
  };
  Set(id::kClick, 0.8f);
  EXPECT_GT(changed(id::kClickTone, 6000.0f), 60);
  EXPECT_GT(changed(id::kClickType, 0.0f), 60);
  EXPECT_GT(changed(id::kClickDecay, 0.02f), 60);
  EXPECT_GT(changed(id::kClick, 0.0f), 60);
  EXPECT_GT(changed(id::kAttack, 0.01f), 60);
}

// And not only when something else has it painted.
TEST_F(ScopeTest, ItRepaintsWhenAnythingInItChanges) {
  const auto repaints = std::make_shared<audio::testing::RepaintRecorder::Areas>();
  scope.setCachedComponentImage(
      new audio::testing::RepaintRecorder(scope.getLocalBounds(), repaints));
  const auto repainted = [&] {
    repaints->clear();
    for (int i = 0; i < 10 && repaints->isEmpty(); ++i) {
      juce::Thread::sleep(20);
      juce::Timer::callPendingTimersSynchronously();
    }
    return repaints->getBounds() == scope.getLocalBounds();
  };
  repainted();
  EXPECT_FALSE(repainted());
  Set(id::kDecay, 0.3f);
  EXPECT_TRUE(repainted());
  Set(id::kDriveType, 1.0f);
  EXPECT_TRUE(repainted());
  Hear(kRate / 10, kRoot);
  EXPECT_TRUE(repainted());
  Hear(512);  // The line moves on.
  EXPECT_TRUE(repainted());
  Hear(kRate);  // And goes.
  EXPECT_TRUE(repainted());
  EXPECT_FALSE(repainted());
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
      {Scope::kTail, {0.0f, -12.0f}, {id::kTail}},
      {Scope::kPeak, {25.0f, 15.0f}, {id::kHold, id::kLevel}},
      {Scope::kDecayBend, {0.0f, 10.0f}, {id::kDecayCurve}},
      {Scope::kEnd, {-40.0f, 0.0f}, {id::kDecay}},
      {Scope::kDip, {60.0f, 50.0f}, {id::kDipTime, id::kDipLevel}}};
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

TEST_F(ScopeTest, TheDipsCornersFollowTheMouseAndLeaveTheRestAlone) {
  Set(id::kDipTime, 0.08f);
  Set(id::kRise, 0.14f);
  Set(id::kHold, 0.1f);
  struct Case {
    Scope::Corner corner;
    Point by;
    std::vector<const char*> sets;
  };
  for (const auto& [corner, by, sets] : {Case{Scope::kDip, {20.0f, 0.0f}, {id::kDipTime}},
                                         Case{Scope::kDip, {0.0f, -20.0f}, {id::kDipLevel}},
                                         Case{Scope::kStart, {0.0f, 15.0f}, {id::kStart}},
                                         Case{Scope::kRisen, {-20.0f, 0.0f}, {id::kRise}},
                                         Case{Scope::kPeak, {20.0f, 0.0f}, {id::kHold}}}) {
    std::vector<float> before;
    for (const auto& dial : kDials) before.push_back(Value(dial.id));
    const auto from = scope.At(corner);
    Drag(from, from + by);
    EXPECT_NEAR(scope.At(corner).x, from.x + by.x, 1.0f) << corner;
    EXPECT_NEAR(scope.At(corner).y, from.y + by.y, 1.0f) << corner;
    scope.mouseUp(Mouse(scope, from + by));
    for (size_t i = 0; i < kDials.size(); ++i) {
      const bool set = std::ranges::any_of(
          sets, [&](const char* id) { return juce::String(id) == kDials[i].id; });
      EXPECT_EQ(Value(kDials[i].id) != before[i], set) << corner << " " << kDials[i].id;
    }
  }
}

// Or it would hide the way to what is there.
TEST_F(ScopeTest, WithNoDipOnlyTheCornerThatMakesOneIsThere) {
  const auto at = [&](Scope::Corner corner) { return scope.At(corner).roundToInt(); };
  const auto hint = [&](Scope::Corner corner) {
    scope.mouseMove(Mouse(scope, scope.At(corner)));
    return Hint();
  };
  EXPECT_TRUE(hint(Scope::kDip).contains("Dip Time")) << Hint();
  EXPECT_TRUE(scope.hitTest(at(Scope::kDip).x, at(Scope::kDip).y));
  EXPECT_FALSE(hint(Scope::kStart).contains("Start")) << Hint();
  EXPECT_FALSE(hint(Scope::kRisen).contains("Rise")) << Hint();
  Set(id::kDipTime, 0.08f);
  EXPECT_TRUE(hint(Scope::kStart).contains("Start 70%")) << Hint();
  EXPECT_TRUE(hint(Scope::kRisen).contains("Rise 100 ms")) << Hint();
}

TEST_F(ScopeTest, WithNoHoldThePeakIsWhatTheMouseTakes) {
  Set(id::kHold, 0.0f);
  for (float dip : {0.0f, 0.08f}) {
    Set(id::kDipTime, dip);
    scope.mouseMove(Mouse(scope, scope.At(Scope::kPeak)));
    EXPECT_TRUE(Hint().contains("Hold")) << Hint();
  }
}

TEST_F(ScopeTest, TheLongestKickFitsThePaper) {
  for (const char* id : {id::kAttack, id::kDipTime, id::kRise, id::kHold, id::kDecay})
    Parameter(id).setValueNotifyingHost(1.0f);
  EXPECT_GT(scope.seconds(), static_cast<float>(plugin->getTailLengthSeconds()));
}

TEST_F(ScopeTest, ACornerDraggedAwayStopsAtTheEdgeOfThePaper) {
  const float edge = static_cast<float>(scope.getWidth() - Scope::kMargin);
  for (const auto corner : {Scope::kEnd, Scope::kLanding}) {
    const auto from = scope.At(corner);
    Drag(from, from.withX(edge));
    const auto at_edge = std::pair{Value(id::kDecay), Value(id::kDropTime)};
    scope.mouseDrag(Mouse(scope, from.withX(4000.0f)));
    EXPECT_NEAR(Value(id::kDecay), at_edge.first, 0.01f) << corner;
    EXPECT_NEAR(Value(id::kDropTime), at_edge.second, 0.01f) << corner;
    EXPECT_NEAR(scope.At(corner).x, edge, 1.0f) << corner;
    scope.mouseUp(Mouse(scope, from.withX(4000.0f)));
    scope.mouseDoubleClick(Mouse(scope, scope.At(corner)));
  }
}

TEST_F(ScopeTest, ACornerCanReachEitherEndOfItsKnobExactly) {
  const auto paper = scope.getLocalBounds().toFloat();
  for (const auto& [corner, id] : {std::pair{Scope::kDrop, id::kDrop},
                                   {Scope::kDropBend, id::kDropCurve},
                                   {Scope::kLanding, id::kTune},
                                   {Scope::kTail, id::kTail},
                                   {Scope::kPeak, id::kLevel},
                                   {Scope::kDecayBend, id::kDecayCurve}}) {
    Set(id::kTune, 98.0f);  // High enough for all of the tail to be on the paper.
    Drag(scope.At(corner), {scope.At(corner).x, -900.0f});
    const float top = Parameter(id).getValue();
    EXPECT_TRUE(paper.contains(scope.At(corner))) << id;
    scope.mouseDrag(Mouse(scope, {scope.At(corner).x, 900.0f}));
    const float bottom = Parameter(id).getValue();
    EXPECT_TRUE(paper.contains(scope.At(corner))) << id;
    scope.mouseUp(Mouse(scope, scope.At(corner)));
    EXPECT_NEAR(std::min(top, bottom), 0.0f, 1e-5f) << id;
    EXPECT_NEAR(std::max(top, bottom), 1.0f, 1e-5f) << id;
    Parameter(id).setValueNotifyingHost(Parameter(id).getDefaultValue());
  }
}

// Whatever the preset, and however flat the curve is there.
TEST_F(ScopeTest, ADragAlongOneAxisLeavesTheOtherAlone) {
  struct Case {
    float drive_type, drive, attack, hold;
  };
  for (const auto& [drive_type, drive, attack, hold] :
       {Case{0.0f, 6.0f, 0.0f, 0.04f}, Case{0.0f, 0.0f, 0.004f, 0.0f},
        Case{1.0f, 12.0f, 0.0f, 0.04f}, Case{2.0f, 10.0f, 0.0f, 0.08f}}) {
    Set(id::kDriveType, drive_type);
    Set(id::kDrive, drive);
    Set(id::kAttack, attack);
    Set(id::kHold, hold);
    for (const auto& [corner, id] : {std::pair{Scope::kPeak, id::kLevel},
                                     {Scope::kLanding, id::kTune},
                                     {Scope::kDecayBend, id::kDecayCurve}}) {
      const float before = Value(id);
      const auto from = scope.At(corner);
      Drag(from, from.translated(1.0f, 0.0f));
      for (float by : {5.0f, 20.0f}) scope.mouseDrag(Mouse(scope, from.translated(by, 0.0f)));
      scope.mouseUp(Mouse(scope, from.translated(20.0f, 0.0f)));
      EXPECT_NEAR(Value(id), before, 0.02f * std::abs(before)) << id << " " << drive_type;
    }
  }
}

TEST_F(ScopeTest, ThePeakSetsTheLevelWithNoHoldToo) {
  Set(id::kAttack, 0.004f);
  Set(id::kHold, 0.0f);
  const auto from = scope.At(Scope::kPeak);
  Drag(from, from.translated(0.0f, 20.0f));
  EXPECT_LT(Value(id::kLevel), -3.5f);
  EXPECT_GT(Value(id::kLevel), -12.0f);
  scope.mouseUp(Mouse(scope, from));
}

TEST_F(ScopeTest, TagsNameThePitchAtItsCorners) {
  Set(id::kTune, 98.0f);
  Set(id::kDrop, 24.0f);
  Set(id::kTail, -12.0f);
  std::vector<juce::String> names;
  for (const auto& tag : scope.Tags()) names.push_back(tag.text);
  EXPECT_EQ(names, (std::vector<juce::String>{"392.0 Hz G", "98.0 Hz G", "49.0 Hz G"}));
}

TEST_F(ScopeTest, TheTailIsOnlyTaggedWhenItGoesSomewhere) {
  EXPECT_EQ(scope.Tags().size(), 2u);
  Set(id::kTail, -1.0f);
  EXPECT_EQ(scope.Tags().size(), 3u);
}

TEST_F(ScopeTest, TagsStayOnThePaperAndApart) {
  juce::Random random(1);
  for (int i = 0; i < 300; ++i) {
    for (auto* parameter : plugin->getParameters())
      parameter->setValueNotifyingHost(random.nextFloat());
    const auto tags = scope.Tags();
    ASSERT_FALSE(tags.empty());
    for (size_t a = 0; a < tags.size(); ++a) {
      EXPECT_TRUE(scope.getLocalBounds().withTrimmedBottom(Scope::kRuler).contains(tags[a].area))
          << tags[a].area.toString();
      EXPECT_LE(
          juce::GlyphArrangement::getStringWidth(juce::Font(audio::look::Type()), tags[a].text),
          static_cast<float>(tags[a].area.getWidth()));
      for (size_t b = 0; b < a; ++b) EXPECT_FALSE(tags[a].area.intersects(tags[b].area));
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
  Gestures tune(Parameter(id::kTune)), time(Parameter(id::kDropTime)), decay(Parameter(id::kDecay));
  const auto from = scope.At(Scope::kLanding);
  Drag(from, from.translated(10.0f, -10.0f));
  scope.mouseDrag(Mouse(scope, from.translated(20.0f, -20.0f)));
  scope.mouseUp(Mouse(scope, from.translated(20.0f, -20.0f)));
  EXPECT_EQ(tune.log, "()");
  EXPECT_EQ(time.log, "()");
  EXPECT_EQ(decay.log, "");
}

TEST_F(ScopeTest, AnotherPointerLeavesADragAlone) {
  Set(id::kDrop, 40.0f);  // With somewhere to be reset to.
  for (const bool closes : {false, true}) {
    Gestures tune(Parameter(id::kTune)), time(Parameter(id::kDropTime)),
        decay(Parameter(id::kDecay)), drop(Parameter(id::kDrop));
    const auto from = scope.At(Scope::kLanding), end = scope.At(Scope::kEnd);
    Drag(from, from.translated(10.0f, -10.0f));
    const float tuned = Value(id::kTune);
    scope.mouseDown(Pen(scope, end));
    scope.mouseDrag(Pen(scope, end.translated(-40.0f, 0.0f)));
    scope.mouseUp(Pen(scope, end.translated(-40.0f, 0.0f)));
    scope.mouseDoubleClick(Pen(scope, scope.At(Scope::kDrop)));
    scope.mouseMove(Pen(scope, end));
    scope.mouseExit(Pen(scope, {}));
    EXPECT_EQ(Value(id::kTune), tuned);
    EXPECT_TRUE(Hint().contains("Tune")) << Hint();
    EXPECT_EQ(tune.log, "(");
    scope.mouseDrag(Mouse(scope, from.translated(20.0f, -20.0f)));
    EXPECT_GT(Value(id::kTune), tuned);
    if (closes) {
      Close();
    } else {
      scope.mouseUp(Mouse(scope, from.translated(20.0f, -20.0f)));
    }
    EXPECT_EQ(tune.log, "()");
    EXPECT_EQ(time.log, "()");
    EXPECT_EQ(decay.log, "");
    EXPECT_EQ(drop.log, "");
  }
}

TEST_F(ScopeTest, ClosingTheWindowEndsADrag) {
  Gestures decay(Parameter(id::kDecay));
  Drag(scope.At(Scope::kEnd), scope.At(Scope::kEnd).translated(-10.0f, 0.0f));
  Close();
  EXPECT_EQ(decay.log, "()");
}

TEST_F(ScopeTest, TheHintIsRightAfterAReset) {
  Set(id::kDecay, 0.37f);
  const auto end = scope.At(Scope::kEnd);
  scope.mouseMove(Mouse(scope, end));
  EXPECT_TRUE(Hint().contains("Decay 370 ms")) << Hint();
  scope.mouseDoubleClick(Mouse(scope, end));
  EXPECT_FALSE(Hint().contains("370 ms")) << Hint();
}

TEST_F(ScopeTest, TheHintSaysWhatACornerSets) {
  EXPECT_EQ(Hint(),
            "Drag the corners to shape the next hit. Only Level changes one that is sounding.");
  scope.mouseMove(Mouse(scope, scope.At(Scope::kLanding)));
  EXPECT_TRUE(Hint().contains("Drop Time 120 ms")) << Hint();
  EXPECT_TRUE(Hint().contains("Tune 49.0 Hz G")) << Hint();
  scope.mouseExit(Mouse(scope, {}));
  EXPECT_EQ(Hint(),
            "Drag the corners to shape the next hit. Only Level changes one that is sounding.");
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

TEST_F(ScopeTest, KeyTrackMovesTheTraceWithTheKeys) {
  const auto low = scope.Trace();
  Hear(64, kRoot + 12);
  EXPECT_EQ(scope.Trace(), low);
  Set(id::kKeyTrack, 1.0f);
  EXPECT_NE(scope.Trace(), low);
}

TEST_F(ScopeTest, TheTraceIsDrawnAsTallAsItsLevel) {
  Set(id::kClick, 0.0f);
  Set(id::kHold, 0.2f);
  const auto top = [&] {
    const auto picture = Picture(scope);
    const auto right = juce::roundToInt(scope.At(Scope::kPeak).x);
    for (int y = 0; y < picture.getHeight(); ++y)
      if (Pixels(picture.getClippedImage({Scope::kMargin, y, right - Scope::kMargin, 1}),
                 kInks.trace) > 0)
        return static_cast<float>(y);
    return -1.0f;
  };
  for (float level : {0.0f, -6.0f, -12.0f}) {
    Set(id::kLevel, level);
    EXPECT_NEAR(top(), scope.At(Scope::kPeak).y, 4.0f) << level;
  }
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
  EXPECT_NEAR(
      static_cast<float>(first),
      Scope::kMargin + std::sqrt(0.1f / scope.seconds()) * static_cast<float>(scope.Trace().size()),
      2.0f);
  Hear(kRate / 10);
  EXPECT_GT(line(), first + 20);
  Hear(kRate);
  EXPECT_EQ(line(), -1);
  Hear(kRate / 10, kRoot);
  EXPECT_NE(line(), -1);
  plugin->reset();
  EXPECT_EQ(line(), -1);
}

TEST_F(ScopeTest, ThePitchGoesFrom20HzTo16kHz) {
  Set(id::kKeyTrack, 1.0f);
  Set(id::kDrop, 0.0f);
  const auto plot = scope.getLocalBounds()
                        .toFloat()
                        .withTrimmedBottom(Scope::kRuler)
                        .reduced(0.0f, audio::look::kGrid);
  const auto height = [&](float hz) {
    Hear(64, kRoot + juce::roundToInt(12.0f * std::log2(hz / Value(id::kTune))));
    return (plot.getBottom() - scope.At(Scope::kDrop).y) / plot.getHeight();
  };
  Set(id::kTune, 200.0f);
  EXPECT_NEAR(height(25.0f), 0.033f, 0.005f);
  EXPECT_NEAR(height(25.0f * 512.0f), 0.967f, 0.005f);  // 12.8 kHz.
  EXPECT_NEAR(height(566.0f), 0.5f, 0.005f);            // The middle, by ear.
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

TEST_F(ScopeTest, ThePitchCurveGoesToItsLandingEvenAfterTheSound) {
  Set(id::kDecay, 0.1f);
  Set(id::kDropTime, 0.16f);
  Set(id::kDropCurve, 0.0f);
  const auto picture = Picture(scope);
  const auto landing = scope.At(Scope::kLanding);
  EXPECT_GT(Pixels(picture.getClippedImage(juce::Rectangle<float>(20.0f, 60.0f)
                                               .withPosition(landing.translated(-30.0f, -60.0f))
                                               .toNearestInt()),
                   kInks.pitch),
            10);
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

TEST_F(ScopeTest, TuneHasRoomForItsReading) {
  const float room = static_cast<float>(Find(id::kTune).getParentComponent()->getWidth());
  for (float hz = 25.0f; hz < 200.0f; hz += 0.7f)
    EXPECT_LE(
        juce::GlyphArrangement::getStringWidth(juce::Font(audio::look::Type()), PitchName(hz)),
        room)
        << PitchName(hz);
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

TEST_F(ScopeTest, NoDipHasNoUseForTheRestOfIt) {
  for (const char* id : {id::kStart, id::kDipLevel, id::kRise}) {
    auto& knob = *Find(id).getParentComponent();
    const auto blue = [&] { return Pixels(Picture(knob), Theme().blue); };
    Set(id::kDipTime, 0.0f);
    EXPECT_EQ(blue(), 0) << id;
    Set(id::kDipTime, 0.05f);
    EXPECT_GT(blue(), 20) << id;
  }
}

TEST_F(ScopeTest, ACrackCrossesTheDarkOfItsMoon) {
  const auto mark = Picture(Find("brand"), 2.0f).getClippedImage(audio::Brand::Mark() * 2);
  const auto at = [&](Point point) {
    return mark.getPixelAt(juce::roundToInt(point.x * static_cast<float>(mark.getWidth())),
                           juce::roundToInt(point.y * static_cast<float>(mark.getHeight())));
  };
  EXPECT_EQ(at({0.61f, 0.45f}), Theme().ink) << "the crack";
  EXPECT_EQ(at({0.2f, 0.45f}), Theme().ink) << "the moon";
  for (const Point dark : {Point(0.75f, 0.35f), Point(0.45f, 0.65f)})
    EXPECT_LT(at(dark).getAlpha(), 100) << dark.toString();
  EXPECT_EQ(Pieces(mark), 1);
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
  Set(id::kDriveType, 2.0f);
  Set(id::kDrive, 9.0f);
  Set(id::kDrop, 60.0f);
  Set(id::kDropTime, 0.15f);
  Set(id::kTail, -5.0f);
  Set(id::kHarmonicsType, 2.0f);
  Set(id::kHarmonics, 0.3f);
  Set(id::kClick, 0.7f);
  Set(id::kClickDecay, 0.02f);
  Hear(kRate / 5, kRoot);
  scope.mouseMove(Mouse(scope, scope.At(Scope::kTail)));
  save("folded.png");
  Hear(2 * kRate);
  for (const auto& dial : kDials)
    Parameter(dial.id).setValueNotifyingHost(Parameter(dial.id).getDefaultValue());
  for (const char* id : {id::kDriveType, id::kHarmonicsType}) Set(id, 0.0f);
  for (const auto& sound : FactorySounds())
    if (juce::String(sound.name) == "Undertow")
      for (const auto& [id, value] : sound.settings) Set(id, value);
  scope.mouseMove(Mouse(scope, scope.At(Scope::kDip)));
  save("dipped.png");
}

}  // namespace
}  // namespace moonquake
