#include "domains/media/libs/audio/testing/editor_test.h"

#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <cstdlib>
#include <set>
#include <string>

#include "domains/media/apps/quokka/scene.h"
#include "domains/media/libs/audio/ui/brand.h"
#include "domains/media/libs/audio/ui/editor.h"

namespace quokka {
namespace {

constexpr int kRate = 48000;

class SceneTest : public audio::testing::EditorTest {
 protected:
  SceneTest() { plugin->prepareToPlay(kRate, 1600); }

  void Set(const juce::String& id, float value) {
    auto& parameter = Parameter(id);
    parameter.setValueNotifyingHost(parameter.convertTo0to1(value));
  }

  // A tone, for as many frames of the picture. Its level is in decibels.
  void Play(int frames, float level_db, bool bypassed = false) {
    juce::AudioBuffer<float> audio(2, kRate / 30);
    juce::MidiBuffer midi;
    for (int f = 0; f < frames; ++f) {
      for (int i = 0; i < audio.getNumSamples(); ++i) {
        // 1 kHz, in one piece from call to call: a jump would be a peak of its own.
        const float wave = std::sin(static_cast<float>(played_++ % 48) * 0.1308997f);
        for (int c = 0; c < 2; ++c)
          audio.setSample(c, i, juce::Decibels::decibelsToGain(level_db) * wave);
      }
      bypassed ? plugin->processBlockBypassed(audio, midi) : plugin->processBlock(audio, midi);
      scene.timerCallback();
    }
  }

  float Shape() const { return scene.Quokka().getWidth() / scene.Quokka().getHeight(); }

  // Presses the left button at `from`, moves `up` and lets go.
  void Drag(juce::Point<float> from, float up) {
    const auto to = from.translated(0.0f, -up);
    const auto now = juce::Time::getCurrentTime();
    const juce::MouseEvent moved(juce::Desktop::getInstance().getMainMouseSource(), to,
                                 juce::ModifierKeys::leftButtonModifier, 0.0f, 0.0f, 0.0f, 0.0f,
                                 0.0f, &scene, &scene, now, from, now, 1, true);
    AsMouse().mouseDown(Mouse(scene, from));
    AsMouse().mouseDrag(moved);
    AsMouse().mouseUp(moved);
  }
  juce::Component& AsMouse() { return scene; }

  void Save(const juce::String& name) {
    const char* const dir = std::getenv("TEST_UNDECLARED_OUTPUTS_DIR");
    if (dir == nullptr) return;
    juce::FileOutputStream out(juce::File(dir).getChildFile(name + ".png"));
    EXPECT_TRUE(juce::PNGImageFormat().writeImageToStream(Picture(*editor, 2.0f), out));
  }

  Scene& scene = Find<Scene>("scene");

 private:
  int played_ = 0;
};

TEST_F(SceneTest, TheQuokkaIsAsTallAsTheSoundIsLoud) {
  const float quiet = scene.Quokka().getHeight();
  Set("ceiling", 0.0f);
  for (float db : {-12.0f, -6.0f, -3.0f}) {
    Play(10, db);
    EXPECT_NEAR(scene.Quokka().getY(), scene.Height(db), 1.0f) << db;
    EXPECT_GT(scene.Quokka().getHeight(), quiet);
  }
  // It goes down again, but not all at once.
  Play(1, -100.0f);
  Play(1, -100.0f);
  EXPECT_GT(scene.Quokka().getHeight(), quiet);
  Play(60, -100.0f);
  EXPECT_EQ(scene.Quokka().getHeight(), quiet);
}

TEST_F(SceneTest, TheBeamSquashesItAndNeverLetsItThrough) {
  Set("ceiling", -3.0f);
  Set("threshold", -3.0f);
  Play(10, -6.0f);
  const float free = Shape();
  EXPECT_GT(scene.Quokka().getY(), scene.Beam().getBottom() + 5.0f);
  float before = free;
  for (float threshold : {-12.0f, -20.0f, -30.0f}) {
    Set("threshold", threshold);
    Play(10, -6.0f);
    EXPECT_NEAR(scene.Quokka().getY(), scene.Beam().getBottom(), 2.0f);
    EXPECT_GE(scene.Quokka().getY(), scene.Beam().getBottom());
    EXPECT_GT(Shape(), before + 0.1f) << threshold;
    before = Shape();
  }
  // Even when the beam comes down on it.
  Set("ceiling", -12.0f);
  EXPECT_GE(scene.Quokka().getY(), scene.Beam().getBottom());
  EXPECT_LE(scene.Quokka().getRight(), static_cast<float>(scene.getWidth()));
}

TEST_F(SceneTest, ABypassedQuokkaIsNotSquashed) {
  Set("threshold", -20.0f);
  Play(10, -12.0f, true);
  EXPECT_NEAR(scene.Quokka().getY(), scene.Height(-12.0f), 1.0f);
  const float bypassed = Shape();
  Play(10, -12.0f);
  EXPECT_GT(Shape(), bypassed + 0.1f);
}

TEST_F(SceneTest, DraggingTheBeamMovesTheCeilingWithTheMouse) {
  Set("ceiling", -2.0f);
  const auto beam = scene.Beam();
  Drag(beam.getCentre(), beam.getBottom() - scene.Height(-8.0f));
  EXPECT_NEAR(Value("ceiling"), -8.0f, 0.2f);
  EXPECT_EQ(Value("threshold"), 0.0f);
  Drag(scene.Beam().getCentre(), 1000.0f);
  EXPECT_EQ(Value("ceiling"), 0.0f);
}

TEST_F(SceneTest, LiftingTheQuokkaMakesItLouder) {
  Drag(scene.Quokka().getCentre(), scene.Height(-10.0f) - scene.Height(0.0f));
  EXPECT_NEAR(Value("threshold"), -10.0f, 0.2f);
  EXPECT_EQ(Value("ceiling"), -1.0f);
  Drag(scene.Quokka().getCentre(), -1000.0f);
  EXPECT_EQ(Value("threshold"), 0.0f);
}

TEST_F(SceneTest, ADoubleClickPutsItBack) {
  Set("ceiling", -9.0f);
  Set("threshold", -9.0f);
  AsMouse().mouseDoubleClick(Mouse(scene, scene.Beam().getCentre()));
  EXPECT_EQ(Value("ceiling"), -1.0f);
  AsMouse().mouseDoubleClick(Mouse(scene, scene.Quokka().getCentre()));
  EXPECT_EQ(Value("threshold"), 0.0f);
}

struct Recorder final : juce::AudioProcessorParameter::Listener {
  void parameterValueChanged(int, float) override { log += 'v'; }
  void parameterGestureChanged(int, bool starting) override { log += starting ? '(' : ')'; }
  std::string log;
};

TEST_F(SceneTest, ADragIsOneGesture) {
  Recorder recorder;
  Parameter("ceiling").addListener(&recorder);
  Drag(scene.Beam().getCentre(), -20.0f);
  Parameter("ceiling").removeListener(&recorder);
  EXPECT_EQ(recorder.log, "(v)");
}

TEST_F(SceneTest, ASecondFingerLeavesADragAlone) {
  Recorder recorder;
  Parameter("ceiling").addListener(&recorder);
  const auto beam = scene.Beam().getCentre();
  AsMouse().mouseDown(Mouse(scene, beam));
  AsMouse().mouseDown(Mouse(scene, {4.0f, scene.Height(-20.0f)}));  // On nothing.
  AsMouse().mouseDown(Mouse(scene, scene.Quokka().getCentre()));
  AsMouse().mouseExit(Mouse(scene, {}));
  AsMouse().mouseUp(Mouse(scene, beam));
  Parameter("ceiling").removeListener(&recorder);
  EXPECT_EQ(recorder.log, "()");
}

TEST_F(SceneTest, ClosingTheWindowEndsADrag) {
  Recorder recorder;
  Parameter("ceiling").addListener(&recorder);
  AsMouse().mouseDown(Mouse(scene, scene.Beam().getCentre()));
  Close();
  Parameter("ceiling").removeListener(&recorder);
  EXPECT_EQ(recorder.log, "()");
}

TEST_F(SceneTest, TheTagKeepsTheMostLongEnoughToRead) {
  EXPECT_EQ(scene.Reduction(), "0.0 dB");
  Set("threshold", -12.0f);
  Play(10, -4.0f);
  EXPECT_NEAR(scene.Reduction().getFloatValue(), -8.1f, 0.1f);
  Play(1, -40.0f);  // Stopping dead has a peak of its own.
  const auto most = scene.Reduction();
  Play(30, -40.0f);
  EXPECT_EQ(scene.Reduction(), most);
  Play(30, -100.0f);
  EXPECT_GT(scene.Reduction().getFloatValue(), -8.0f);
}

TEST_F(SceneTest, TheCreeperIsTheLastFiveSeconds) {
  Set("threshold", -12.0f);
  Set("auto", 0.0f);
  const auto leaves = [&] { return Pixels(Picture(scene), juce::Colour(0xff4f8f45)); };
  Play(1, -100.0f);
  const int none = leaves();
  Play(10, -4.0f);
  EXPECT_GT(leaves(), none + 50);
  Play(130, -100.0f);
  EXPECT_GT(leaves(), none + 50);
  Play(60, -100.0f);
  EXPECT_EQ(leaves(), none);
}

TEST_F(SceneTest, ItsMeterGoesOnUnderAPage) {
  for (const auto& item : Items(dynamic_cast<audio::Editor&>(*editor).More()))
    if (item.text.startsWith("About")) item.action();
  ASSERT_FALSE(scene.isVisible());
  juce::AudioBuffer<float> audio(2, 1600);
  for (int c = 0; c < 2; ++c)
    for (int i = 0; i < audio.getNumSamples(); ++i)
      audio.setSample(c, i, std::sin(static_cast<float>(i) * 0.1308997f));
  juce::MidiBuffer midi;
  const float quiet = scene.Quokka().getHeight();
  plugin->processBlock(audio, midi);
  const auto end = juce::Time::getMillisecondCounter() + 60'000;
  while (scene.Quokka().getHeight() == quiet && juce::Time::getMillisecondCounter() < end) {
    juce::Thread::sleep(2);
    juce::Timer::callPendingTimersSynchronously();
  }
  EXPECT_GT(scene.Quokka().getHeight(), quiet);
}

TEST_F(SceneTest, TheHintSaysWhatTheMouseIsOver) {
  auto& hint = Find<juce::Label>("hint");
  EXPECT_EQ(hint.getText(), "Drag the quokka up for louder, or the beam to set the ceiling");
  AsMouse().mouseMove(Mouse(scene, scene.Beam().getCentre()));
  EXPECT_TRUE(hint.getText().startsWith("Ceiling -1.0 dB")) << hint.getText();
  AsMouse().mouseMove(Mouse(scene, scene.Quokka().getCentre()));
  EXPECT_TRUE(hint.getText().startsWith("Threshold 0.0 dB")) << hint.getText();
  AsMouse().mouseExit(Mouse(scene, {}));
  EXPECT_TRUE(hint.getText().startsWith("Drag the quokka"));
  // The rest of the picture is not for dragging.
  EXPECT_FALSE(AsMouse().hitTest(4, scene.getHeight() / 2));
}

TEST_F(SceneTest, AutomaticReleaseHasNoUseForTheKnob) {
  auto& release = *Find("release").getParentComponent();
  const auto blue = [&] { return Pixels(Picture(release), Theme().blue); };
  EXPECT_EQ(blue(), 0);
  Set("auto", 0.0f);
  EXPECT_GT(blue(), 50);
}

TEST_F(SceneTest, ItsMarkIsAQuokkasFace) {
  const auto mark = Picture(Find("brand"), 2.0f).getClippedImage(audio::Brand::Mark() * 2);
  const auto at = [&](float x, float y) {
    return mark.getPixelAt(juce::roundToInt(x * static_cast<float>(mark.getWidth())),
                           juce::roundToInt(y * static_cast<float>(mark.getHeight())));
  };
  EXPECT_EQ(Pieces(mark), 1);
  EXPECT_EQ(at(0.5f, 0.35f), Theme().ink);
  for (float side : {-1.0f, 1.0f}) {
    EXPECT_EQ(at(0.5f + side * 0.31f, 0.16f), Theme().ink) << "an ear";
    EXPECT_EQ(at(0.5f + side * 0.2f, 0.5f).getAlpha(), 0) << "an eye";
  }
  EXPECT_EQ(at(0.5f, 0.62f).getAlpha(), 0) << "the nose";
}

TEST_F(SceneTest, EveryQuoteFitsTheSign) {
  for (const auto& quote : kQuotes) {
    const auto lines = juce::StringArray::fromLines(quote.words);
    EXPECT_LE(lines.size(), 3) << quote.words;
    for (const auto& line : lines)
      EXPECT_LE(juce::GlyphArrangement::getStringWidth(Scene::SignLetters(), line),
                Scene::kSignText)
          << line;
  }
}

TEST_F(SceneTest, TheSignSaysWhatItIsGiven) {
  scene.Say(kQuotes[0]);
  const auto before = Picture(scene);
  scene.Say(kQuotes[1]);
  EXPECT_FALSE(Same(Picture(scene), before));
  EXPECT_TRUE(scene.getTitle().contains(kQuotes[1].who)) << scene.getTitle();
}

TEST_F(SceneTest, TheSignKeepsItsOwnCopyOfTheQuote) {
  Quote quote = kQuotes[0];
  scene.Say(quote);
  const auto before = Picture(scene);
  quote = kQuotes[1];
  EXPECT_TRUE(Same(Picture(scene), before));
}

TEST_F(SceneTest, AWindowOpensWithAnyOfTheQuotes) {
  std::set<juce::String> seen;
  for (int i = 0; i < 200; ++i) {
    Close();
    editor.reset(plugin->createEditorAndMakeActive());
    seen.insert(Find("scene").getTitle());
  }
  EXPECT_EQ(seen.size(), kQuotes.size());
}

TEST(MeterTest, KeepsTheMostUntilItIsTaken) {
  Meter meter;
  meter.Add({.out = 0.4f, .reduction_db = 1.0f});
  meter.Add({.out = 0.3f, .reduction_db = 6.0f});
  meter.Add({.out = 0.1f, .reduction_db = 0.0f});
  const auto most = meter.Take();
  EXPECT_EQ(most.out, 0.4f);
  EXPECT_EQ(most.reduction_db, 6.0f);
  EXPECT_EQ(meter.Take().out, 0.0f);
}

// For the README, and for looking at.
TEST_F(SceneTest, Pictures) {
  scene.Say(kQuotes[0]);
  Play(12, -14.0f);
  Save("initial");
  Set("threshold", -10.0f);
  Set("ceiling", -2.0f);
  for (int bar = 0; bar < 5; ++bar)
    for (float db : {-5.0f, -9.0f, -7.0f, -12.0f, -6.0f, -10.0f}) Play(5, db);
  Play(1, -6.0f);
  Save("working");
  scene.Say(kQuotes[4]);
  Set("threshold", -26.0f);
  Set("ceiling", -9.0f);
  for (float db : {-2.0f, -6.0f, -1.0f, -8.0f, -4.0f, 0.0f}) Play(5, db);
  Play(5, 0.0f);
  Save("squashed");
}

}  // namespace
}  // namespace quokka
