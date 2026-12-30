#include "domains/media/libs/audio/testing/editor_test.h"

#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <cstdlib>
#include <vector>

#include "domains/media/apps/magpie/scene.h"
#include "domains/media/apps/magpie/testing.h"
#include "domains/media/libs/audio/plugin/plugin.h"

namespace magpie {
namespace {

class EditorTest : public audio::testing::EditorTest {
 protected:
  EditorTest() { plugin->prepareToPlay(48000, 512); }
  ~EditorTest() override { folder.deleteRecursively(); }

  static testing::Bytes Recording(float seconds) {
    std::vector<float> samples(static_cast<size_t>(48000.0f * seconds));
    for (size_t i = 0; i < samples.size(); ++i) {
      const float t = static_cast<float>(i) / static_cast<float>(samples.size());
      samples[i] = 0.4f * std::sin(0.05f * static_cast<float>(i)) * (1.0f - t) *
                   (0.55f + 0.45f * std::sin(40.0f * t));
    }
    return testing::Wav(samples);
  }
  juce::File Write(const juce::String& name, const testing::Bytes& bytes) const {
    const auto file = folder.getChildFile(name);
    file.create();
    EXPECT_TRUE(file.replaceWithData(bytes.data(), bytes.size()));
    return file;
  }
  juce::FileDragAndDropTarget& Target() {
    return dynamic_cast<juce::FileDragAndDropTarget&>(*editor);
  }
  void Drop(const juce::File& file) {
    Target().filesDropped({file.getFullPathName()}, 10, 10);
    scene.timerCallback();
  }
  void Play(int samples, int note = 60) {
    juce::AudioBuffer<float> audio(2, samples);
    juce::MidiBuffer midi;
    if (note > 0) midi.addEvent(juce::MidiMessage::noteOn(1, note, juce::uint8{100}), 0);
    plugin->processBlock(audio, midi);
    scene.timerCallback();
  }
  // From one point of the scene to another.
  void Drag(juce::Point<float> from, juce::Point<float> to) {
    const auto now = juce::Time::getCurrentTime();
    const juce::MouseEvent end(juce::Desktop::getInstance().getMainMouseSource(), to,
                               juce::ModifierKeys::leftButtonModifier, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                               &scene, &scene, now, from, now, 1, true);
    juce::Component& picture = scene;
    picture.mouseDown(Mouse(scene, from));
    picture.mouseDrag(end);
    picture.mouseUp(end);
  }

  const juce::File folder =
      juce::File(::testing::TempDir()).getNonexistentChildFile("magpie", "", false);
  Scene& scene = Find<Scene>("scene");
};

TEST_F(EditorTest, ADroppedFileIsPlayedAndNamed) {
  EXPECT_EQ(scene.Title(), juce::CharPointer_UTF8("Something shiny \u00b7 4.00 s"));
  Drop(Write("caw.wav", Recording(1.5f)));
  EXPECT_EQ(scene.Title(), juce::CharPointer_UTF8("caw.wav \u00b7 1.50 s"));
  Find<juce::Button>("eject").onClick();
  scene.timerCallback();
  EXPECT_TRUE(scene.Title().startsWith("Something shiny"));
}

// Whatever it is, so that it can say what is wrong with it.
TEST_F(EditorTest, AnyOneFileIsWelcome) {
  EXPECT_TRUE(Target().isInterestedInFileDrag({"/a/caw.WAV"}));
  EXPECT_TRUE(Target().isInterestedInFileDrag({"/a/caw.mp3"}));
  EXPECT_FALSE(Target().isInterestedInFileDrag({"/a/caw.wav", "/a/coo.wav"}));
}

TEST_F(EditorTest, AFileItCannotPlaySaysWhyUntilOneItCan) {
  Drop(Write("words.wav", testing::Bytes(100, 'x')));
  EXPECT_EQ(scene.Title(), "That isn't a WAV or AIFF file");
  Drop(Write("caw.wav", Recording(1.0f)));
  EXPECT_TRUE(scene.Title().startsWith("caw.wav"));
}

TEST_F(EditorTest, EjectingClearsWhatWentWrong) {
  Drop(Write("words.wav", testing::Bytes(100, 'x')));
  Find<juce::Button>("eject").onClick();
  scene.timerCallback();
  EXPECT_TRUE(scene.Title().startsWith("Something shiny"));
}

// The last one's would be anywhere in it.
TEST_F(EditorTest, AnotherRecordingStartsUntrimmedAndInTune) {
  const auto trim = [&] {
    for (const char* id : {"tune", "start", "end", "loop_start"})
      Parameter(id).setValueNotifyingHost(0.4f);
    Parameter("cutoff").setValueNotifyingHost(0.4f);
  };
  const auto expect = [&](bool trimmed) {
    for (const char* id : {"tune", "start", "end", "loop_start"})
      EXPECT_NEAR(Parameter(id).getValue(), trimmed ? 0.4f : Parameter(id).getDefaultValue(), 1e-4f)
          << id;
    EXPECT_NEAR(Parameter("cutoff").getValue(), 0.4f, 1e-4f);
  };
  trim();
  Drop(Write("words.wav", testing::Bytes(100, 'x')));
  expect(true);
  Drop(Write("caw.wav", Recording(1.0f)));
  expect(false);
  trim();
  Find<juce::Button>("eject").onClick();
  expect(false);
}

TEST_F(EditorTest, AProjectWhoseRecordingCannotBePlayedSaysSo) {
  dynamic_cast<audio::Plugin&>(*plugin).presets().Attach({.name = "caw.wav", .data = "?"});
  scene.timerCallback();
  EXPECT_EQ(scene.Title(), "caw.wav: What was saved is damaged");
  Picture(scene);
}

TEST_F(EditorTest, TheMarkersCanBeDragged) {
  const float high = 8.0f * audio::look::kGrid;
  const float low = static_cast<float>(scene.getHeight()) - 5.0f * audio::look::kGrid;
  Drag({scene.Across(0.0f), high}, {scene.Across(0.2f), high});
  EXPECT_NEAR(Value("start"), 0.2f, 0.01f);
  Drag({scene.Across(1.0f), high}, {scene.Across(0.6f), high});
  EXPECT_NEAR(Value("end"), 0.6f, 0.01f);
  // Only a loop has somewhere to go back to.
  Drag({scene.Across(0.25f), low}, {scene.Across(0.4f), low});
  EXPECT_NEAR(Value("loop_start"), 0.25f, 0.01f);
  Parameter("loop").setValueNotifyingHost(1.0f);
  Drag({scene.Across(0.25f), low}, {scene.Across(0.4f), low});
  EXPECT_NEAR(Value("loop_start"), 0.4f, 0.01f);
}

TEST_F(EditorTest, NoMarkerIsDraggedPastTheEnd) {
  const float high = 8.0f * audio::look::kGrid;
  Drag({scene.Across(1.0f), high}, {scene.Across(0.5f), high});
  Drag({scene.Across(0.0f), high}, {scene.Across(0.9f), high});
  EXPECT_NEAR(Value("start"), 0.5f, 0.01f);
  // Together, they can still be parted.
  Drag({scene.Across(0.5f), high}, {scene.Across(0.8f), high});
  EXPECT_NEAR(Value("end"), 0.8f, 0.01f);
  Drag({scene.Across(0.8f), high}, {scene.Across(0.1f), high});
  EXPECT_NEAR(Value("end"), Value("start"), 0.01f);
}

TEST_F(EditorTest, TheBirdWalksWithTheNoteAndGoesBack) {
  Parameter("start").setValueNotifyingHost(0.25f);
  EXPECT_NEAR(scene.Feet().x, scene.Across(0.25f), 0.1f);
  Play(48000);  // Of four seconds.
  EXPECT_NEAR(scene.Feet().x, scene.Across(0.5f), 1.0f);
  Play(4 * 48000, 0);
  EXPECT_NEAR(scene.Feet().x, scene.Across(0.25f), 0.1f);
}

TEST_F(EditorTest, WhatALoopOrASyncLeavesUnusedIsGray) {
  const auto blue = [&](const char* id) {
    return Pixels(Picture(*Find(id).getParentComponent()), Theme().blue);
  };
  Parameter("loop_start").setValueNotifyingHost(0.7f);
  EXPECT_EQ(blue("loop_start"), 0);
  Parameter("loop").setValueNotifyingHost(1.0f);
  EXPECT_GT(blue("loop_start"), 50);
  EXPECT_GT(blue("echo_time"), 50);
  Parameter("echo_sync").setValueNotifyingHost(0.5f);
  EXPECT_EQ(blue("echo_time"), 0);
}

// For looking at, and for README.md.
TEST_F(EditorTest, Pictures) {
  const char* const dir = std::getenv("TEST_UNDECLARED_OUTPUTS_DIR");
  if (dir == nullptr) GTEST_SKIP();
  const auto save = [&](const char* name) {
    juce::FileOutputStream out(juce::File(dir).getChildFile(name));
    EXPECT_TRUE(juce::PNGImageFormat().writeImageToStream(Picture(*editor, 2.0f), out));
  };
  save("initial.png");
  Drop(Write("magpie at dawn.wav", Recording(2.5f)));
  for (const auto& [id, value] : {std::pair{"loop", 1.0f},
                                  {"start", 0.05f},
                                  {"end", 0.8f},
                                  {"loop_start", 0.45f},
                                  {"cutoff", 0.6f},
                                  {"drive", 0.4f},
                                  {"echo", 0.5f},
                                  {"reverb", 0.4f},
                                  {"echo_sync", 0.55f}})
    Parameter(id).setValueNotifyingHost(value);
  DragSource("Envelope", Find("cutoff"));
  DragSource("Velocity", Find("cutoff"));
  DragSource("Mod Wheel", Find("tune"));
  Play(28000);
  save("looped.png");
}

}  // namespace
}  // namespace magpie
