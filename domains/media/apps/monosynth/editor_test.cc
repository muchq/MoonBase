#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

#include "domains/media/apps/monosynth/look.h"

namespace monosynth {
namespace {

float Luminance(juce::Colour colour) {
  const auto linear = [](float c) {
    return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
  };
  return 0.2126f * linear(colour.getFloatRed()) + 0.7152f * linear(colour.getFloatGreen()) +
         0.0722f * linear(colour.getFloatBlue());
}

// WCAG contrast ratio.
float Contrast(juce::Colour a, juce::Colour b) {
  const float la = Luminance(a), lb = Luminance(b);
  return (std::max(la, lb) + 0.05f) / (std::min(la, lb) + 0.05f);
}

class EditorTest : public ::testing::Test {
 protected:
  EditorTest() : plugin(createPluginFilter()), editor(plugin->createEditorAndMakeActive()) {}
  ~EditorTest() override { Close(); }

  // The order JUCE's format wrappers use.
  void Close() {
    if (editor != nullptr) plugin->editorBeingDeleted(editor.get());
    editor.reset();
  }

  juce::RangedAudioParameter& Parameter(const juce::String& id) {
    for (auto* parameter : plugin->getParameters()) {
      auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(parameter);
      if (ranged != nullptr && ranged->getParameterID() == id) return *ranged;
    }
    throw std::runtime_error("no parameter " + id.toStdString());
  }

  // Everything below the editor, depth first.
  std::vector<juce::Component*> Descendants() const {
    std::vector<juce::Component*> all;
    const std::function<void(juce::Component&)> visit = [&](juce::Component& parent) {
      for (auto* child : parent.getChildren()) {
        all.push_back(child);
        visit(*child);
      }
    };
    visit(*editor);
    return all;
  }

  template <typename T = juce::Component>
  T& Find(const juce::String& id) const {
    for (auto* component : Descendants())
      if (auto* match = dynamic_cast<T*>(component);
          match != nullptr && component->getComponentID() == id)
        return *match;
    throw std::runtime_error("no component " + id.toStdString());
  }

  juce::Image Picture(juce::Component& component, float scale = 1.0f) const {
    return component.createComponentSnapshot(component.getLocalBounds(), false, scale);
  }

  static int WarmPixels(const juce::Image& image) {
    int count = 0;
    for (int y = 0; y < image.getHeight(); ++y)
      for (int x = 0; x < image.getWidth(); ++x) {
        const auto pixel = image.getPixelAt(x, y);
        count += pixel.getRed() > pixel.getBlue() + 24;
      }
    return count;
  }

  static bool Same(const juce::Image& a, const juce::Image& b) {
    for (int y = 0; y < a.getHeight(); ++y)
      for (int x = 0; x < a.getWidth(); ++x)
        if (a.getPixelAt(x, y) != b.getPixelAt(x, y)) return false;
    return a.getBounds() == b.getBounds();
  }

  juce::ScopedJuceInitialiser_GUI juce_;
  std::unique_ptr<juce::AudioProcessor> plugin;
  std::unique_ptr<juce::AudioProcessorEditor> editor;
};

TEST_F(EditorTest, EveryParameterHasAControl) {
  for (auto* parameter : plugin->getParameters()) {
    const auto id = dynamic_cast<juce::RangedAudioParameter&>(*parameter).getParameterID();
    EXPECT_NO_THROW(Find(id)) << id;
  }
}

TEST_F(EditorTest, KnobsAndParametersFollowEachOther) {
  for (auto* parameter : plugin->getParameters()) {
    auto& ranged = dynamic_cast<juce::RangedAudioParameter&>(*parameter);
    if (ranged.getParameterID() == "wave") continue;
    auto& knob = Find<juce::Slider>(ranged.getParameterID());
    knob.setValue(knob.proportionOfLengthToValue(0.75), juce::sendNotificationSync);
    EXPECT_NEAR(ranged.getValue(), 0.75f, 0.001f) << ranged.getParameterID();
    ranged.setValueNotifyingHost(0.25f);
    EXPECT_NEAR(knob.valueToProportionOfLength(knob.getValue()), 0.25, 0.001)
        << ranged.getParameterID();
    EXPECT_EQ(knob.getTextFromValue(knob.getValue()), ranged.getCurrentValueAsText());
    EXPECT_TRUE(knob.isDoubleClickReturnEnabled());
    EXPECT_NEAR(knob.valueToProportionOfLength(knob.getDoubleClickReturnValue()),
                ranged.getDefaultValue(), 0.001);
  }
}

TEST_F(EditorTest, WaveButtonsAndParameterFollowEachOther) {
  auto& wave = Parameter("wave");
  Find<juce::Button>("Triangle").setToggleState(true, juce::sendNotificationSync);
  EXPECT_EQ(wave.getCurrentValueAsText(), "Triangle");
  EXPECT_FALSE(Find<juce::Button>("Saw").getToggleState());
  wave.setValueNotifyingHost(wave.convertTo0to1(1));
  EXPECT_TRUE(Find<juce::Button>("Square").getToggleState());
  EXPECT_FALSE(Find<juce::Button>("Triangle").getToggleState());
}

TEST_F(EditorTest, TheSceneFollowsTheSound) {
  auto& scene = Find("scene");
  for (const char* id : {"cutoff", "resonance", "attack", "decay", "sustain", "release"}) {
    const auto before = Picture(scene);
    auto& parameter = Parameter(id);
    parameter.setValueNotifyingHost(parameter.getValue() > 0.5f ? 0.1f : 0.9f);
    EXPECT_FALSE(Same(before, Picture(scene))) << id;
  }
  // The control: a picture of the same settings is the same picture.
  EXPECT_TRUE(Same(Picture(scene), Picture(scene)));
}

// Counts repaint requests, which a component off screen drops.
struct RepaintCounter final : juce::CachedComponentImage {
  explicit RepaintCounter(std::shared_ptr<int> count) : count_(std::move(count)) {}
  void paint(juce::Graphics&) override {}
  bool invalidateAll() override { return ++*count_ > 0; }
  bool invalidate(const juce::Rectangle<int>&) override { return ++*count_ > 0; }
  void releaseResources() override {}
  const std::shared_ptr<int> count_;  // Closing the editor repaints after the test body ends.
};

TEST_F(EditorTest, TheSceneRepaintsWhenTheSoundChanges) {
  auto& scene = Find("scene");
  Picture(scene);
  const auto repaints = std::make_shared<int>(0);
  scene.setCachedComponentImage(new RepaintCounter(repaints));  // Takes ownership.
  const auto run_timers = [&] {
    for (int i = 0; i < 20 && *repaints == 0; ++i) {
      juce::Thread::sleep(20);
      juce::Timer::callPendingTimersSynchronously();
    }
  };
  *repaints = 0;  // Attaching it counts as one.
  run_timers();
  EXPECT_EQ(*repaints, 0);
  Parameter("cutoff").setValueNotifyingHost(0.1f);
  run_timers();
  EXPECT_GT(*repaints, 0);
}

TEST_F(EditorTest, ClosingWhileThePluginRunsIsSafe) {
  Close();
  Parameter("cutoff").setValueNotifyingHost(0.1f);
  editor.reset(plugin->createEditorAndMakeActive());
  EXPECT_NEAR(Find<juce::Slider>("cutoff").getValue(), Parameter("cutoff").convertFrom0to1(0.1f),
              0.01);
}

// The visual language, as README.md states it.

TEST_F(EditorTest, EverythingSitsOnTheGrid) {
  const auto on_grid = [](int length) { return length % look::kGrid == 0; };
  EXPECT_TRUE(on_grid(editor->getWidth()) && on_grid(editor->getHeight()));
  ASSERT_FALSE(Descendants().empty());
  for (auto* component : Descendants()) {
    const auto bounds =
        editor->getLocalArea(component->getParentComponent(), component->getBounds());
    EXPECT_TRUE(on_grid(bounds.getX()) && on_grid(bounds.getY()) && on_grid(bounds.getWidth()) &&
                on_grid(bounds.getHeight()))
        << component->getComponentID() << " " << bounds.toString();
    EXPECT_FALSE(bounds.isEmpty()) << component->getComponentID();
    EXPECT_TRUE(editor->getLocalBounds().contains(bounds)) << component->getComponentID();
    for (auto* sibling : component->getParentComponent()->getChildren())
      EXPECT_TRUE(sibling == component || !sibling->getBounds().intersects(component->getBounds()))
          << component->getComponentID() << " overlaps " << sibling->getComponentID();
  }
}

TEST_F(EditorTest, OnlyWhatThePlayerSetIsWarm) {
  for (auto* component : Descendants()) {
    if (dynamic_cast<juce::Slider*>(component) == nullptr) continue;
    auto& parameter = Parameter(component->getComponentID());
    parameter.setValueNotifyingHost(0.0f);
    EXPECT_EQ(WarmPixels(Picture(*component)), 0) << component->getComponentID();
    parameter.setValueNotifyingHost(1.0f);
    EXPECT_GT(WarmPixels(Picture(*component)), 100) << component->getComponentID();
  }
  for (const char* wave : {"Saw", "Square", "Triangle"}) {
    auto& button = Find<juce::Button>(wave);
    button.setToggleState(true, juce::sendNotificationSync);
    EXPECT_GT(WarmPixels(Picture(button)), 10) << wave;
    Find<juce::Button>(wave == std::string("Saw") ? "Square" : "Saw")
        .setToggleState(true, juce::sendNotificationSync);
    EXPECT_EQ(WarmPixels(Picture(button)), 0) << wave;
  }
}

TEST_F(EditorTest, NothingAroundTheControlsIsWarm) {
  for (auto* component : Descendants())
    if (dynamic_cast<juce::Slider*>(component) != nullptr)
      Parameter(component->getComponentID()).setValueNotifyingHost(0.0f);
  Find("scene").setVisible(false);
  EXPECT_GT(WarmPixels(Picture(*editor)), 0);  // The selected wave.
  for (const char* wave : {"Saw", "Square", "Triangle"}) Find(wave).setVisible(false);
  EXPECT_EQ(WarmPixels(Picture(*editor)), 0);
}

TEST_F(EditorTest, TheSunIsAlwaysUp) {
  Parameter("sustain").setValueNotifyingHost(1.0f);
  for (float cutoff : {0.0f, 0.3f, 0.6f, 1.0f}) {
    for (float resonance : {0.0f, 1.0f}) {
      Parameter("cutoff").setValueNotifyingHost(cutoff);
      Parameter("resonance").setValueNotifyingHost(resonance);
      EXPECT_GT(WarmPixels(Picture(Find("scene"))), 400) << cutoff << " " << resonance;
    }
  }
}

// The sun, found by its colour and held by mouse events.
class SunTest : public EditorTest {
 protected:
  juce::Point<float> Sun() const {
    const auto image = Picture(scene);
    double x_sum = 0, y_sum = 0;
    int count = 0;
    for (int y = 0; y < image.getHeight(); ++y)
      for (int x = 0; x < image.getWidth(); ++x) {
        const auto pixel = image.getPixelAt(x, y);
        if (pixel.getRed() <= pixel.getBlue() + 24) continue;
        x_sum += x + 0.5;
        y_sum += y + 0.5;
        ++count;
      }
    return {static_cast<float>(x_sum / count), static_cast<float>(y_sum / count)};
  }

  juce::MouseEvent Mouse(juce::Point<float> at) const {
    const auto now = juce::Time::getCurrentTime();
    return {juce::Desktop::getInstance().getMainMouseSource(),
            at,
            juce::ModifierKeys::leftButtonModifier,
            0.0f,
            0.0f,
            0.0f,
            0.0f,
            0.0f,
            &scene,
            &scene,
            now,
            at,
            now,
            1,
            false};
  }

  void Drag(juce::Point<float> from, juce::Point<float> to) {
    scene.mouseDown(Mouse(from));
    scene.mouseDrag(Mouse(from + (to - from) * 0.5f));
    scene.mouseDrag(Mouse(to));
    scene.mouseUp(Mouse(to));
  }

  juce::Component& scene = Find("scene");
  juce::RangedAudioParameter& cutoff = Parameter("cutoff");
  juce::RangedAudioParameter& resonance = Parameter("resonance");
};

TEST_F(SunTest, FollowsTheMouseAndSetsTheFilter) {
  // High enough to be clear of the hills, so its middle is its centre.
  resonance.setValueNotifyingHost(0.6f);
  const auto start = Sun();
  const float cutoff_before = cutoff.getValue();
  Drag(start, start + juce::Point<float>(-200.0f, -8.0f));
  EXPECT_NEAR(Sun().x, start.x - 200.0f, 1.0f);
  EXPECT_NEAR(Sun().y, start.y - 8.0f, 1.0f);
  EXPECT_LT(cutoff.getValue(), cutoff_before);
  EXPECT_GT(resonance.getValue(), 0.6f);
  EXPECT_NEAR(Find<juce::Slider>("cutoff").getValue(), cutoff.convertFrom0to1(cutoff.getValue()),
              0.1);
}

TEST_F(SunTest, PickedUpOffCentreItDoesNotJump) {
  resonance.setValueNotifyingHost(0.6f);
  const auto start = Sun();
  const auto edge = start + juce::Point<float>(15.0f, 10.0f);
  Drag(edge, edge);
  EXPECT_NEAR(Sun().x, start.x, 0.5f);
  EXPECT_NEAR(Sun().y, start.y, 0.5f);
}

TEST_F(SunTest, StopsAtTheEndsOfTheRange) {
  resonance.setValueNotifyingHost(0.6f);
  Drag(Sun(), {5000.0f, -5000.0f});
  EXPECT_NEAR(cutoff.getValue(), 1.0f, 1e-3f);
  EXPECT_NEAR(resonance.getValue(), 1.0f, 1e-3f);
  Drag(Sun(), {-5000.0f, 5000.0f});
  EXPECT_NEAR(cutoff.getValue(), 0.0f, 1e-3f);
  EXPECT_NEAR(resonance.getValue(), 0.0f, 1e-3f);
}

TEST_F(SunTest, OnlyTheSunTakesTheMouse) {
  const auto sun = Sun().roundToInt();
  EXPECT_TRUE(scene.hitTest(sun.x, sun.y));
  for (int distance : {-100, 100}) EXPECT_FALSE(scene.hitTest(sun.x + distance, sun.y));
  EXPECT_FALSE(scene.hitTest(sun.x, scene.getHeight() - 1));
}

TEST_F(SunTest, DoubleClickResetsTheFilter) {
  cutoff.setValueNotifyingHost(0.9f);
  resonance.setValueNotifyingHost(0.9f);
  scene.mouseDoubleClick(Mouse(Sun()));
  EXPECT_NEAR(cutoff.getValue(), cutoff.getDefaultValue(), 1e-4f);
  EXPECT_NEAR(resonance.getValue(), resonance.getDefaultValue(), 1e-4f);
}

// What a host needs to write automation and one undo step.
TEST_F(SunTest, ADragIsOneGesturePerParameter) {
  struct Recorder final : juce::AudioProcessorParameter::Listener {
    void parameterValueChanged(int, float) override { log += 'v'; }
    void parameterGestureChanged(int, bool starting) override { log += starting ? '(' : ')'; }
    std::string log;
  };
  Recorder recorders[2];
  cutoff.addListener(&recorders[0]);
  resonance.addListener(&recorders[1]);
  const auto start = Sun();
  Drag(start, start + juce::Point<float>(40.0f, -20.0f));
  cutoff.removeListener(&recorders[0]);
  resonance.removeListener(&recorders[1]);
  for (const auto& recorder : recorders) EXPECT_EQ(recorder.log, "(vv)");
}

TEST_F(EditorTest, TextIsReadable) {
  EXPECT_GE(Contrast(look::kPaper, look::kNight), 7.0f);
  EXPECT_GE(Contrast(look::kHaze, look::kNight), 4.5f);
  EXPECT_GE(Contrast(look::kPeach, look::kNight), 4.5f);
}

TEST_F(EditorTest, TextIsTheBundledTypeface) {
  EXPECT_EQ(look::Type().getTypefacePtr()->getName(), "Inter");
}

// Leaves pictures in the test's outputs, for a person to look at.
TEST_F(EditorTest, WritesPictures) {
  const char* const dir = std::getenv("TEST_UNDECLARED_OUTPUTS_DIR");
  if (dir == nullptr) GTEST_SKIP() << "not run by bazel";
  const auto write = [&](const char* name) {
    juce::FileOutputStream out(juce::File(dir).getChildFile(name));
    EXPECT_TRUE(juce::PNGImageFormat().writeImageToStream(Picture(*editor, 2.0f), out));
  };
  write("initial.png");
  for (const auto& [id, value] : {std::pair{"wave", 0.5f},
                                  {"cutoff", 0.4f},
                                  {"resonance", 0.9f},
                                  {"attack", 0.6f},
                                  {"sustain", 0.9f},
                                  {"release", 0.7f}})
    Parameter(id).setValueNotifyingHost(value);
  write("resonant.png");
}

}  // namespace
}  // namespace monosynth
