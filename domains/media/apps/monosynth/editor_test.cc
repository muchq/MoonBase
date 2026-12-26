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
