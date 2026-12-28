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
    Show(audio);
  }
  // A 1 kHz tone at this many decibels.
  void Hold(float db, int samples) {
    juce::AudioBuffer<float> audio(2, samples);
    for (int c = 0; c < 2; ++c)
      for (int i = 0; i < samples; ++i)
        audio.setSample(
            c, i,
            juce::Decibels::decibelsToGain(db) *
                std::sin(juce::MathConstants<float>::twoPi * static_cast<float>(i % 48) / 48.0f));
    Show(audio);
  }
  void Show(juce::AudioBuffer<float>& audio) {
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

TEST_F(EditorTest, TheReadingIsTheMostInTheLastSecond) {
  const auto reading = [&] { return Find<juce::Label>("reading").getText(); };
  EXPECT_EQ(reading(), "0.0 dB down");
  Hold(6.0f, 48000);
  EXPECT_NEAR(reading().getFloatValue(), 7.0f, 0.15f);  // To the ceiling at -1.
  Hold(-60.0f, 24000);
  EXPECT_NEAR(reading().getFloatValue(), 7.0f, 0.15f);
  Parameter(id::kMode).setValueNotifyingHost(1.0f);
  Hold(-60.0f, 3 * 48000);
  EXPECT_EQ(reading(), "0.0 dB down");
}

TEST_F(EditorTest, TheMistIsTheLevelThatComesOut) {
  // How much of the window has changed since it was silent.
  const auto silent = Picture(Scene());
  const auto mist = [&] {
    const auto now = Picture(Scene());
    int count = 0;
    for (int y = 0; y < now.getHeight(); ++y)
      for (int x = 0; x < now.getWidth(); ++x)
        count += now.getPixelAt(x, y) != silent.getPixelAt(x, y);
    return static_cast<float>(count) / static_cast<float>(now.getWidth() * now.getHeight());
  };
  Hold(-24.0f, 5 * 48000);
  EXPECT_NEAR(mist(), 1.0f / 3.0f, 0.05f);  // Of the 36 dB it shows.
  Hold(-12.0f, 5 * 48000);
  EXPECT_NEAR(mist(), 2.0f / 3.0f, 0.05f);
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
