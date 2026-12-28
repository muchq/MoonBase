#include "domains/media/libs/audio/testing/editor_test.h"

#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <cstdlib>

#include "domains/media/apps/moonroof/parameters.h"
#include "domains/media/libs/audio/ui/space.h"

namespace moonroof {
namespace {

class EditorTest : public audio::testing::EditorTest {
 protected:
  EditorTest() { plugin->prepareToPlay(48000, 512); }

  // Four seconds of a beat, for the window to show.
  void Play(float level) {
    juce::AudioBuffer<float> audio(2, 4 * 48000);
    for (int c = 0; c < 2; ++c)
      for (int i = 0; i < audio.getNumSamples(); ++i) {
        const auto beat = static_cast<float>(i % 24000) / 24000.0f;
        audio.setSample(
            c, i, level * std::exp(-4.0f * beat) * std::sin(0.02f * static_cast<float>(i % 24000)));
      }
    juce::MidiBuffer midi;
    plugin->processBlock(audio, midi);
    dynamic_cast<juce::Timer&>(Scene()).timerCallback();
  }
  juce::Component& Scene() { return Find("scene"); }

  int Reduction() { return Pixels(Picture(Scene()), art_->envelope); }

  void Save(const juce::String& name) {
    if (const char* const dir = std::getenv("TEST_UNDECLARED_OUTPUTS_DIR")) {
      juce::FileOutputStream out(juce::File(dir).getChildFile(name + ".png"));
      EXPECT_TRUE(juce::PNGImageFormat().writeImageToStream(Picture(*editor, 2.0f), out));
    }
  }

  const juce::SharedResourcePointer<audio::NightSpace> art_;
};

TEST_F(EditorTest, TheWindowShowsHowMuchItTurnsDown) {
  Play(0.5f);
  EXPECT_EQ(Reduction(), 0);
  Play(1.5f);
  const int some = Reduction();
  EXPECT_GT(some, 100);
  Play(8.0f);
  EXPECT_GT(Reduction(), 2 * some);
}

TEST_F(EditorTest, TheReleaseKnobIsGrayOnAuto) {
  auto& release = *Find(id::kRelease).getParentComponent();
  const auto blue = [&] { return Pixels(Picture(release), Theme().blue); };
  EXPECT_EQ(blue(), 0);
  Choice(id::kMode, "Manual").setToggleState(true, juce::sendNotificationSync);
  EXPECT_GT(blue(), 50);
  Choice(id::kMode, "Auto").setToggleState(true, juce::sendNotificationSync);
  EXPECT_EQ(blue(), 0);
}

TEST_F(EditorTest, Pictures) {
  Save("initial");
  Parameter(id::kThreshold).setValueNotifyingHost(0.65f);
  Choice(id::kMode, "Manual").setToggleState(true, juce::sendNotificationSync);
  Play(1.0f);
  Save("limiting");
}

}  // namespace
}  // namespace moonroof
