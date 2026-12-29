#include "domains/media/libs/audio/testing/editor_test.h"

#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdlib>
#include <numbers>
#include <random>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "domains/media/apps/panini/colours.h"
#include "domains/media/apps/panini/poster.h"
#include "domains/media/apps/panini/scene.h"
#include "domains/media/libs/audio/plugin/plugin.h"
#include "domains/media/libs/audio/ui/brand.h"
#include "domains/media/libs/audio/ui/controls.h"
#include "domains/media/libs/audio/ui/editor.h"

namespace panini {
namespace {

using audio::StereoPart;

constexpr int kRate = 48000;

struct Recorder final : juce::AudioProcessorParameter::Listener {
  void parameterValueChanged(int, float) override { log += 'v'; }
  void parameterGestureChanged(int, bool starting) override { log += starting ? '(' : ')'; }
  std::string log;
};

class SceneTest : public audio::testing::EditorTest {
 protected:
  SceneTest() { plugin->prepareToPlay(kRate, 1600); }

  void Set(const juce::String& id, float value) {
    auto& parameter = Parameter(id);
    parameter.setValueNotifyingHost(parameter.convertTo0to1(value));
  }
  void Play(std::vector<float>& sound) {
    juce::MidiBuffer midi;
    for (size_t at = 0; at < sound.size(); at += 1600) {
      const auto size = std::min<size_t>(1600, sound.size() - at);
      juce::AudioBuffer<float> audio(2, static_cast<int>(size));
      for (int c = 0; c < 2; ++c) audio.copyFrom(c, 0, sound.data() + at, static_cast<int>(size));
      plugin->processBlock(audio, midi);
      std::copy_n(audio.getReadPointer(0), size, sound.data() + at);
      scene.timerCallback();
    }
  }
  std::vector<float> Tone(float hz, float level, float seconds) const {
    std::vector<float> sound(static_cast<size_t>(seconds * kRate));
    for (size_t i = 0; i < sound.size(); ++i)
      sound[i] = level * static_cast<float>(std::sin(2.0 * std::numbers::pi * hz *
                                                     static_cast<double>(i) / kRate));
    return sound;
  }

  juce::MouseEvent Moved(juce::Point<float> from, juce::Point<float> by) {
    const auto now = juce::Time::getCurrentTime();
    return {juce::Desktop::getInstance().getMainMouseSource(),
            from + by,
            juce::ModifierKeys::leftButtonModifier,
            0.0f,
            0.0f,
            0.0f,
            0.0f,
            0.0f,
            &scene,
            &scene,
            now,
            from,
            now,
            1,
            true};
  }
  void Drag(juce::Point<float> from, juce::Point<float> by) {
    AsMouse().mouseDown(Mouse(scene, from));
    AsMouse().mouseDrag(Moved(from, by));
    AsMouse().mouseUp(Moved(from, by));
  }
  void Scroll(juce::Point<float> at, float up) {
    AsMouse().mouseWheelMove(Mouse(scene, at), {0.0f, up, false, true, false});
  }
  juce::Component& AsMouse() { return scene; }
  // How far apart two are, in the channel where they are furthest.
  static float Apart(juce::Colour a, juce::Colour b) {
    return std::max({std::abs(a.getFloatRed() - b.getFloatRed()),
                     std::abs(a.getFloatGreen() - b.getFloatGreen()),
                     std::abs(a.getFloatBlue() - b.getFloatBlue())});
  }
  // Whether the mouse on a band changes the picture there.
  bool Shows(size_t band, juce::Point<float> where) {
    AsMouse().mouseExit(Mouse(scene, {}));
    const auto before = Picture(scene);
    AsMouse().mouseMove(Mouse(scene, scene.At(band)));
    const auto over = Picture(scene);
    const auto at = where.toInt();
    return Apart(before.getPixelAt(at.x, at.y), over.getPixelAt(at.x, at.y)) > 0.02f;
  }
  // That far down the picture.
  float Down(float db) const { return scene.Y(-db) - scene.Y(0.0f); }

  void Save(const juce::String& name) {
    const char* const dir = std::getenv("TEST_UNDECLARED_OUTPUTS_DIR");
    if (dir == nullptr) return;
    juce::FileOutputStream out(juce::File(dir).getChildFile(name + ".png"));
    EXPECT_TRUE(juce::PNGImageFormat().writeImageToStream(Picture(*editor, 2.0f), out));
  }

  Scene& scene = Find<Scene>("scene");
};

// What comes out after a click, beside where the curve is drawn.
TEST_F(SceneTest, TheCurveIsWhatTheFiltersDo) {
  for (float rate : {44100.0f, 48000.0f, 96000.0f}) {
    plugin->prepareToPlay(rate, 1600);
    plugin->setRateAndBufferSizeDetails(rate, 1600);
    for (const auto& [low, high] : {std::pair{0.0f, 1.0f}, {1.0f, 0.0f}, {3.0f, 4.0f}}) {
      Set("low_shape", low);
      Set("low_freq", 90.0f);
      Set("low_gain", 9.0f);
      Set("low_mid_gain", -7.0f);
      Set("high_mid_gain", 12.0f);
      Set("high_mid_width", 0.3f);
      Set("high_shape", high);
      Set("high_freq", 14000.0f);
      Set("high_gain", -12.0f);
      plugin->reset();
      std::vector<float> click(static_cast<size_t>(rate));
      click[0] = 1.0f;
      Play(click);
      for (float hz : {30.0f, 90.0f, 400.0f, 1500.0f, 2500.0f, 9000.0f, 14000.0f, 19000.0f}) {
        std::complex<double> sum = 0.0;
        for (size_t i = 0; i < click.size(); ++i)
          sum += static_cast<double>(click[i]) *
                 std::polar(1.0, -2.0 * std::numbers::pi * hz * static_cast<double>(i) / rate);
        const auto db = static_cast<float>(20.0 * std::log10(std::abs(sum)));
        if (db > -60.0f)
          EXPECT_NEAR(scene.CurveDb(StereoPart::kMid, hz), db, 0.05f) << hz << " at " << rate;
      }
    }
  }
}

// It is the only thing there that is so dark.
TEST_F(SceneTest, TheCurveIsDrawnWhereItIs) {
  const auto drawn = [&](float hz) {
    const auto picture = Picture(scene);
    const int x = juce::roundToInt(scene.X(hz)),
              y = juce::roundToInt(scene.Y(scene.CurveDb(StereoPart::kMid, hz)));
    float least = 1.0f;
    for (int near = y - 1; near <= y + 1; ++near)
      least = std::min(least, picture.getPixelAt(x, near).getBrightness());
    return least;
  };
  // Clear of the points and their widths.
  for (float gain : {0.0f, 12.0f, -12.0f}) {
    Set("high_mid_gain", gain);
    for (float hz : {40.0f, 200.0f, 1500.0f, 4000.0f, 18000.0f})
      EXPECT_LT(drawn(hz), 0.35f) << hz << " with " << gain;
  }
}

TEST_F(SceneTest, TheSpectrumIsDrawnWhereItIs) {
  auto tone = Tone(1000.0f, 0.1f, 0.5f);
  const auto before = Picture(scene);
  Play(tone);
  const auto after = Picture(scene);
  const int x = juce::roundToInt(scene.X(1000.0f));
  const auto changed = [&](float db) {
    const int y = juce::roundToInt(scene.SpectrumY(db));
    return before.getPixelAt(x, y) != after.getPixelAt(x, y);
  };
  EXPECT_TRUE(changed(-60.0f));
  EXPECT_FALSE(changed(-10.0f));
  // It ends above the frequencies, so nothing there shows where its sides are.
  const int side = juce::roundToInt(scene.X(20000.0f)), foot = scene.getHeight() - 16;
  EXPECT_LT(Apart(after.getPixelAt(side - 4, foot), after.getPixelAt(side + 4, foot)), 0.01f);
}

TEST_F(SceneTest, OutputIsHeardButIsNotInTheCurve) {
  const auto peak = [&] {
    plugin->reset();
    auto tone = Tone(1000.0f, 0.5f, 0.2f);
    Play(tone);
    return *std::max_element(tone.begin(), tone.end());
  };
  EXPECT_NEAR(peak(), 0.5f, 0.001f);
  Set("output", -6.0f);
  EXPECT_NEAR(peak(), 0.5f * juce::Decibels::decibelsToGain(-6.0f), 0.001f);
  EXPECT_EQ(scene.CurveDb(StereoPart::kMid, 1000.0f), 0.0f);
}

TEST_F(SceneTest, ABypassIsWhatCameIn) {
  Set("low_mid_gain", 12.0f);
  Set("output", -6.0f);
  const auto tone = Tone(400.0f, 0.3f, 0.03f);
  for (bool bypassed : {true, false}) {
    plugin->reset();
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> audio(2, 1440);
    for (int c = 0; c < 2; ++c) audio.copyFrom(c, 0, tone.data(), 1440);
    bypassed ? plugin->processBlockBypassed(audio, midi) : plugin->processBlock(audio, midi);
    EXPECT_EQ(std::equal(tone.begin(), tone.end(), audio.getReadPointer(1)), bypassed);
  }
}

TEST_F(SceneTest, ABareNumberIsInTheUnitShownWhereItFits) {
  const auto typed = [&](float hz, const char* text) {
    Set("high_freq", hz);
    auto& knob = dynamic_cast<audio::Knob&>(*Find("high_freq").getParentComponent());
    juce::Component& mouse = knob;
    const auto at = Mouse(knob, {knob.getWidth() / 2.0f, knob.getHeight() - 4.0f});
    mouse.mouseDown(at);
    mouse.mouseUp(at);
    auto& box = Find<juce::TextEditor>("high_freq typed");
    box.setText(text, juce::dontSendNotification);
    box.onReturnKey();
    return Value("high_freq");
  };
  EXPECT_NEAR(typed(8000.0f, "10"), 10000.0f, 1.0f);
  EXPECT_NEAR(typed(8000.0f, "20"), 20000.0f, 1.0f);
  EXPECT_NEAR(typed(8000.0f, "0.5"), 500.0f, 1.0f);
  EXPECT_NEAR(typed(8000.0f, "500"), 500.0f, 1.0f) << "There is no 500 kHz";
  EXPECT_NEAR(typed(8000.0f, "500 Hz"), 500.0f, 1.0f);
  EXPECT_NEAR(typed(400.0f, "600"), 600.0f, 1.0f);
  EXPECT_NEAR(typed(400.0f, "2.5k"), 2500.0f, 1.0f);
}

TEST_F(SceneTest, EachPointIsOnTheCurve) {
  Set("low_mid_gain", 6.0f);
  Set("high_mid_gain", -9.0f);
  Set("high_gain", 5.0f);
  for (size_t i = 0; i < kBands.size(); ++i) {
    const float hz = Value(kBands[i].freq);
    EXPECT_NEAR(scene.At(i).x, scene.X(hz), 0.01f);
    EXPECT_NEAR(scene.At(i).y, scene.Y(scene.CurveDb(StereoPart::kMid, hz)), 0.01f);
    EXPECT_NEAR(scene.Hz(scene.X(hz)), hz, 0.01f * hz);
  }
  // And stay in the picture, wherever it goes.
  for (const auto& ids : kBands) {
    Set(ids.freq, 20000.0f);
    Set(ids.gain, 18.0f);
  }
  EXPECT_GE(scene.At(1).y, Scene::kPoint / 2.0f);
  EXPECT_LE(scene.At(1).x, static_cast<float>(scene.getWidth()));
  for (const auto& ids : kBands) {
    Set(ids.freq, 20.0f);
    Set(ids.gain, -18.0f);
  }
  EXPECT_LE(scene.At(1).y, static_cast<float>(scene.getHeight()));
  EXPECT_GE(scene.At(1).x, 0.0f);
}

TEST_F(SceneTest, MidAndSideEachHaveALine) {
  // From how dark it is, as there is nothing else so dark there.
  const auto drawn = [&](float hz, float db) {
    const auto picture = Picture(scene);
    // More than a dash and the gap after it.
    float least = 1.0f;
    for (int x = -8; x <= 8; ++x)
      for (int y = -1; y <= 1; ++y)
        least = std::min(
            least,
            picture.getPixelAt(juce::roundToInt(scene.X(hz)) + x, juce::roundToInt(scene.Y(db)) + y)
                .getBrightness());
    return least < 0.35f;
  };
  Set("low_mid_gain", -9.0f);
  Set("low_mid_width", 3.0f);
  Set("high_mid_gain", 6.0f);
  Set("high_mid_freq", 4000.0f);
  EXPECT_FALSE(scene.split());
  EXPECT_FALSE(drawn(300.0f, 0.0f));
  Set("low_mid_channel", 2.0f);
  EXPECT_TRUE(scene.split());
  EXPECT_NEAR(scene.CurveDb(StereoPart::kMid, 400.0f), 0.0f, 0.1f);
  EXPECT_NEAR(scene.CurveDb(StereoPart::kSide, 400.0f), -9.0f, 0.1f);
  EXPECT_TRUE(drawn(300.0f, scene.CurveDb(StereoPart::kMid, 300.0f)));
  EXPECT_TRUE(drawn(300.0f, scene.CurveDb(StereoPart::kSide, 300.0f)));
  EXPECT_FALSE(drawn(300.0f, -4.0f));
  // Each point is on its own, and one on both is on the mid's.
  EXPECT_NEAR(scene.At(1).y, scene.Y(-9.0f), 0.5f);
  EXPECT_NEAR(scene.At(2).y, scene.Y(scene.CurveDb(StereoPart::kMid, 4000.0f)), 0.01f);
  Drag(scene.At(1), {0.0f, -Down(4.0f)});
  EXPECT_NEAR(Value("low_mid_gain"), -5.0f, 0.1f);
  Set("low_mid_channel", 1.0f);
  EXPECT_NEAR(scene.CurveDb(StereoPart::kMid, 400.0f), -5.0f, 0.2f);
  EXPECT_NEAR(scene.CurveDb(StereoPart::kSide, 400.0f), 0.0f, 0.2f);
}

TEST_F(SceneTest, TheSidesLineIsDashed) {
  // How much of it is inked, away from anything else.
  const auto inked = [&](StereoPart part) {
    const auto picture = Picture(scene);
    const int first = juce::roundToInt(scene.X(30.0f)), last = juce::roundToInt(scene.X(48.0f));
    int count = 0;
    for (int x = first; x < last; ++x) {
      const int y = juce::roundToInt(scene.Y(scene.CurveDb(part, scene.Hz(static_cast<float>(x)))));
      count += std::min(picture.getPixelAt(x, y - 1).getBrightness(),
                        picture.getPixelAt(x, y).getBrightness()) < 0.35f;
    }
    return static_cast<float>(count) / static_cast<float>(last - first);
  };
  Set("low_freq", 1000.0f);
  Set("low_channel", 2.0f);
  // Again once it has moved, as it is kept between pictures.
  for (float gain : {4.0f, -9.0f}) {
    Set("low_gain", gain);
    EXPECT_GT(inked(StereoPart::kMid), 0.99f);
    EXPECT_GT(inked(StereoPart::kSide), 0.4f);
    EXPECT_LT(inked(StereoPart::kSide), 0.85f);
  }
  // One that is off keeps its line, as its point is on it.
  Set("low_on", 0.0f);
  EXPECT_TRUE(scene.split());
}

TEST_F(SceneTest, AChannelsPictureLightsWhatItWorksOn) {
  auto& channel = Find("low_channel menu");
  const auto picture = [&] { return Pixels(Picture(channel), Theme().blue); };
  const int both = picture();
  Set("low_channel", 1.0f);
  const int middle = picture();
  Set("low_channel", 2.0f);
  const int sides = picture();
  // Two short bars are more than a tall one.
  EXPECT_GT(both, sides);
  EXPECT_GT(sides, middle);
  EXPECT_GT(middle, 0);
}

TEST_F(SceneTest, EachLineIsNamedBesideItsEnd) {
  // A name is over a piece of its line: how much of the darkest row there is dark, from the
  // highest name to the lowest.
  struct Name {
    int y, dark, far;  // How far right the word goes.
  };
  const auto names = [&] {
    const auto picture = Picture(scene);
    const int left = juce::roundToInt(scene.X(20000.0f)) + 4;
    std::vector<Name> found;
    int far = 0;
    for (int y = 0; y < scene.getHeight(); ++y) {
      int dark = 0;
      int last = 0;
      for (int x = left; x < scene.getWidth(); ++x)
        if (picture.getPixelAt(x, y).getBrightness() < 0.4f) ++dark, last = x;
      if (dark >= 18) {
        if (found.empty() || y > found.back().y + 3) found.push_back({y, dark, far});
        far = 0;
      } else {
        far = std::max(far, last);
      }
    }
    return found;
  };
  EXPECT_TRUE(names().empty());
  Set("low_mid_channel", 2.0f);
  Set("low_mid_freq", 14000.0f);  // Clear of the names.
  Set("high_channel", 1.0f);
  Set("high_freq", 3000.0f);
  // Together, apart either way up, and off the top and the bottom either way up.
  for (const auto& [mid, side, others] : {std::tuple{0.0f, 0.0f, 0.0f},
                                          {0.0f, -18.0f, 0.0f},
                                          {0.0f, 18.0f, 0.0f},
                                          {18.0f, 9.0f, 18.0f},
                                          {9.0f, 18.0f, 18.0f},
                                          {-9.0f, -18.0f, -18.0f},
                                          {-18.0f, -9.0f, -18.0f}}) {
    Set("high_gain", mid);
    Set("low_mid_gain", side);
    Set("high_mid_freq", 14000.0f);
    Set("high_mid_width", 4.0f);
    Set("high_mid_gain", others);
    const auto found = names();
    ASSERT_EQ(found.size(), 2u) << mid << " " << side;
    EXPECT_GE(found[1].y - found[0].y, 16);
    EXPECT_GE(found[0].y, 16);
    EXPECT_LT(found[1].y, scene.getHeight() - 32);
    // The side's has gaps in it.
    const bool side_first = found[0].dark < found[1].dark;
    // And is the longer word.
    EXPECT_EQ(side_first, found[0].far > found[1].far);
    EXPECT_EQ(side_first, side > mid) << mid << " " << side;
    if (others == 0.0f && side != mid)
      for (const auto& [part, name] : {std::pair{StereoPart::kMid, found[side_first ? 1 : 0]},
                                       {StereoPart::kSide, found[side_first ? 0 : 1]}})
        EXPECT_NEAR(name.y, scene.Y(scene.CurveDb(part, 20000.0f)), 10.0f);
  }
}

TEST_F(SceneTest, WhatIsOnTheSideIsHeardThere) {
  Set("low_mid_gain", 12.0f);
  Set("low_mid_channel", 2.0f);
  const auto tone = Tone(400.0f, 0.1f, 0.5f);
  const auto peak = [&](float other) {
    plugin->reset();
    const int size = static_cast<int>(tone.size());
    plugin->prepareToPlay(kRate, size);
    juce::AudioBuffer<float> audio(2, size);
    audio.copyFrom(0, 0, tone.data(), size);
    audio.copyFrom(1, 0, tone.data(), size, other);
    juce::MidiBuffer midi;
    plugin->processBlock(audio, midi);
    return audio.getMagnitude(size / 2, size / 2);
  };
  EXPECT_NEAR(peak(1.0f), 0.1f, 0.001f);
  EXPECT_NEAR(peak(-1.0f), 0.1f * juce::Decibels::decibelsToGain(12.0f), 0.002f);
  Set("low_mid_channel", 1.0f);
  EXPECT_NEAR(peak(1.0f), 0.1f * juce::Decibels::decibelsToGain(12.0f), 0.002f);
  EXPECT_NEAR(peak(-1.0f), 0.1f, 0.001f);
}

TEST_F(SceneTest, PresetsForTheSideLeaveTheMiddleAlone) {
  auto& presets = dynamic_cast<audio::Plugin&>(*plugin).presets();
  const auto db = [&](StereoPart part, float hz) { return scene.CurveDb(part, hz); };
  ASSERT_TRUE(presets.Load({"Bass in the Middle", true}));
  for (float hz : {40.0f, 150.0f, 1000.0f}) EXPECT_EQ(db(StereoPart::kMid, hz), 0.0f) << hz;
  EXPECT_LT(db(StereoPart::kSide, 40.0f), -24.0f);
  EXPECT_NEAR(db(StereoPart::kSide, 400.0f), 0.0f, 0.5f);
  ASSERT_TRUE(presets.Load({"Wide Air", true}));
  for (float hz : {40.0f, 250.0f, 15000.0f}) EXPECT_EQ(db(StereoPart::kMid, hz), 0.0f) << hz;
  EXPECT_GT(db(StereoPart::kSide, 15000.0f), 2.5f);
}

TEST_F(SceneTest, AProjectFrom100OpensAsItSounded) {
  juce::MemoryBlock saved;
  plugin->getStateInformation(saved);
  const auto xml =
      juce::AudioProcessor::getXmlFromBinary(saved.getData(), static_cast<int>(saved.getSize()));
  const auto starts = [](const BandIds& ids) {
    return std::vector<std::pair<const char*, float>>{
        {ids.channel, 0.0f}, {ids.range, 0.0f}, {ids.threshold, -24.0f}};
  };
  for (const auto& ids : kBands)
    for (const auto& [id, start] : starts(ids)) {
      auto* const later = xml->getChildByAttribute("id", id);
      ASSERT_NE(later, nullptr);
      xml->removeChildElement(later, true);
      Set(id, 2.0f);
    }
  juce::AudioProcessor::copyXmlToBinary(*xml, saved);
  plugin->setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
  for (const auto& ids : kBands)
    for (const auto& [id, start] : starts(ids)) EXPECT_NEAR(Value(id), start, 1e-4f) << id;
  // An Audio Unit's automation finds the ones from then by their place among them.
  for (auto* parameter : plugin->getParameters()) {
    const auto id = dynamic_cast<juce::RangedAudioParameter&>(*parameter).getParameterID();
    const bool later =
        id.endsWith("_channel") || id.endsWith("_range") || id.endsWith("_threshold");
    EXPECT_EQ(parameter->getVersionHint(), later ? 2 : 1) << id;
  }
}

TEST_F(SceneTest, AMonoTrackHasNoSides) {
  Set("low_mid_gain", 12.0f);
  Set("low_mid_channel", 2.0f);
  Set("high_mid_gain", 6.0f);
  Set("high_mid_channel", 1.0f);
  auto& channel = *Find("low_mid_channel menu").getParentComponent();
  const auto lit = [&] { return Pixels(Picture(channel), Theme().blue); };
  EXPECT_GT(lit(), 20);
  auto layout = plugin->getBusesLayout();
  for (const bool mono : {true, false}) {
    layout.getChannelSet(true, 0) = layout.getChannelSet(false, 0) =
        mono ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo();
    ASSERT_TRUE(plugin->setBusesLayout(layout));
    scene.timerCallback();
    EXPECT_EQ(scene.split(), !mono);
    EXPECT_NEAR(scene.CurveDb(StereoPart::kMid, 400.0f), 0.0f, 0.3f);
    EXPECT_NEAR(scene.CurveDb(StereoPart::kMid, 2500.0f), 6.0f, 0.1f);
    EXPECT_EQ(lit() > 20, !mono);
    AsMouse().mouseMove(Mouse(scene, scene.At(1)));
    EXPECT_TRUE(Find<juce::Label>("hint").getText().startsWith(
        mono ? "Low Mid (Side, silent in mono) 400" : "Low Mid (Side) 400"));
  }
}

TEST_F(SceneTest, TheCurveMovesWithTheSound) {
  Set("low_mid_freq", 1000.0f);
  Set("low_mid_gain", 3.0f);
  Set("low_mid_range", -12.0f);
  Set("low_mid_threshold", -40.0f);
  const auto rest = scene.At(1);
  EXPECT_NEAR(scene.CurveDb(StereoPart::kMid, 1000.0f), 3.0f, 0.1f);
  // So that only the sound is left to draw it again.
  scene.timerCallback();
  const auto still = Picture(scene);
  auto tone = Tone(1000.0f, 0.5f, 0.3f);
  Play(tone);
  const float moved = scene.CurveDb(StereoPart::kMid, 1000.0f);
  EXPECT_NEAR(moved, -9.0f, 0.2f);
  // What is heard is what is shown.
  EXPECT_NEAR(
      juce::Decibels::gainToDecibels(*std::max_element(tone.end() - 1600, tone.end()) / 0.5f),
      moved, 0.2f);
  // The line goes, and the point stays, as that is what the mouse holds.
  EXPECT_EQ(scene.At(1), rest);
  const auto there = [&](const juce::Image& picture) {
    const float x = std::round(scene.X(1000.0f)) + 14.0f;  // Clear of the point's line.
    const float y = scene.Y(scene.CurveDb(StereoPart::kMid, scene.Hz(x)));
    return picture.getPixelAt(static_cast<int>(x), static_cast<int>(y)).getBrightness();
  };
  EXPECT_LT(there(Picture(scene)), 0.35f);
  EXPECT_GT(there(still), 0.6f);
  // It goes back once a host stops, without another block.
  for (int i = 0; i < 60; ++i) scene.timerCallback();
  EXPECT_NEAR(scene.CurveDb(StereoPart::kMid, 1000.0f), 3.0f, 0.01f);
}

TEST_F(SceneTest, AMovedCurveStaysThroughAKnobOrALongBlock) {
  Set("low_mid_freq", 1000.0f);
  Set("low_mid_range", -12.0f);
  Set("low_mid_threshold", -40.0f);
  auto tone = Tone(1000.0f, 0.5f, 0.3f);
  Play(tone);
  const auto moved = [&] { return scene.CurveDb(StereoPart::kMid, 1000.0f); };
  Set("output", 1.0f);
  scene.timerCallback();
  EXPECT_NEAR(moved(), -12.0f, 0.2f);
  // 8192 samples take five of these.
  for (int i = 0; i < 4; ++i) scene.timerCallback();
  EXPECT_NEAR(moved(), -12.0f, 0.2f);
}

TEST_F(SceneTest, EachBandMovesByItsOwnKnobs) {
  const std::array<float, 4> at{30.0f, 400.0f, 2500.0f, 15000.0f};
  Set("low_freq", 400.0f);
  Set("high_freq", 2000.0f);
  for (size_t i = 0; i < kBands.size(); ++i) {
    const auto& ids = kBands[i];
    const auto db = [&] {
      plugin->reset();
      auto tone = Tone(at[i], 0.1f, 0.5f);
      Play(tone);
      return scene.CurveDb(StereoPart::kMid, at[i]);
    };
    Set(ids.range, -12.0f);
    Set(ids.threshold, -40.0f);
    EXPECT_NEAR(db(), -12.0f, 0.6f) << ids.name;
    Set(ids.threshold, 0.0f);
    EXPECT_NEAR(db(), 0.0f, 0.2f) << ids.name;
    Set(ids.range, 0.0f);
  }
}

TEST_F(SceneTest, PresetsTameOnlyWhatIsLoud) {
  auto& presets = dynamic_cast<audio::Plugin&>(*plugin).presets();
  for (const auto& [name, hz] : {std::pair{"De-Ess", 6500.0f}, {"Tame the Boom", 120.0f}}) {
    ASSERT_TRUE(presets.Load({name, true}));
    const auto db = [&, hz = hz](float level) {
      plugin->reset();
      auto tone = Tone(hz, level, 0.5f);
      Play(tone);
      return juce::Decibels::gainToDecibels(*std::max_element(tone.end() - 1600, tone.end()) /
                                            level);
    };
    const float quiet = db(0.003f);
    EXPECT_NEAR(quiet, scene.CurveDb(StereoPart::kMid, hz), 0.3f) << name;
    EXPECT_LT(db(0.7f), quiet - 3.0f) << name;
  }
}

TEST_F(SceneTest, AShelfsLineEndsWhereItsCurveDoes) {
  const auto shows = [&](float db) {
    const auto at = [&] {
      return Picture(scene).getPixelAt(juce::roundToInt(scene.At(0).x) - 1,
                                       juce::roundToInt(scene.Y(db)));
    };
    Set("low_range", 0.0f);
    const auto without = at();
    Set("low_range", -12.0f);
    return Apart(at(), without) > 0.1f;
  };
  Set("low_freq", 130.0f);
  Set("low_gain", 6.0f);
  // Half way up it, where its point is.
  EXPECT_TRUE(shows(-2.0f));
  EXPECT_FALSE(shows(-5.0f));
  // A cut goes nowhere.
  Set("low_shape", 2.0f);
  Set("low_width", 1.9f);
  EXPECT_FALSE(shows(-8.0f));
}

TEST_F(SceneTest, ALineShowsHowFarABandGoes) {
  // The column through a point, at a level.
  const auto shows = [&](float db) {
    const auto at = [&](const juce::Image& picture) {
      return picture.getPixelAt(juce::roundToInt(scene.At(1).x) - 1, juce::roundToInt(scene.Y(db)));
    };
    Set("low_mid_range", 0.0f);
    const auto without = at(Picture(scene));
    Set("low_mid_range", -12.0f);
    return Apart(at(Picture(scene)), without) > 0.1f;
  };
  Set("low_mid_freq", 700.0f);
  Set("low_mid_gain", 3.0f);
  EXPECT_TRUE(shows(-4.0f));
  EXPECT_TRUE(shows(-8.5f));
  EXPECT_FALSE(shows(-10.5f));
  Set("low_mid_on", 0.0f);
  EXPECT_FALSE(shows(-4.0f));
}

TEST_F(SceneTest, TheNamesStayWhileTheirLinesMove) {
  Set("low_channel", 1.0f);
  for (float channel : {1.0f, 2.0f}) {
    Set("high_channel", channel);
    Set("high_freq", 4000.0f);
    Set("high_range", -12.0f);
    Set("high_threshold", -60.0f);
    const auto names = [&] {
      const auto picture = Picture(scene);
      std::vector<juce::uint32> found;
      for (int y = 0; y < scene.getHeight(); ++y)
        for (int x = juce::roundToInt(scene.X(20000.0f)) + 4; x < scene.getWidth(); ++x)
          found.push_back(picture.getPixelAt(x, y).getARGB());
      return found;
    };
    for (int i = 0; i < 60; ++i) scene.timerCallback();
    const auto still = names();
    auto tone = Tone(10000.0f, 0.5f, 0.3f);
    // Out of step on the right, for the side to have some of it.
    juce::AudioBuffer<float> audio(2, static_cast<int>(tone.size()));
    audio.copyFrom(0, 0, tone.data(), audio.getNumSamples());
    audio.clear(1, 0, audio.getNumSamples());
    juce::MidiBuffer midi;
    plugin->prepareToPlay(kRate, audio.getNumSamples());
    plugin->processBlock(audio, midi);
    scene.timerCallback();
    EXPECT_LT(scene.CurveDb(channel == 1.0f ? StereoPart::kMid : StereoPart::kSide, 20000.0f),
              -11.0f);
    EXPECT_EQ(names(), still);
  }
}

TEST_F(SceneTest, ARangesLineEndsOnlyWhereItsBandDoes) {
  // How many pixels of its colour there are on a row, by a level.
  const auto across = [&](float db) {
    const auto picture = Picture(scene);
    const auto at = scene.At(1);
    int count = 0;
    for (int x = -8; x <= 8; ++x)
      count += Apart(picture.getPixelAt(juce::roundToInt(at.x) + x, juce::roundToInt(scene.Y(db))),
                     kBandColours[1]) < 0.2f;
    return count;
  };
  Set("low_mid_freq", 700.0f);
  Set("low_mid_range", 18.0f);
  EXPECT_GE(across(18.0f), 8);
  // It goes further than the picture does.
  Set("low_mid_gain", 12.0f);
  EXPECT_GE(across(22.0f), 1);
  EXPECT_LE(across(23.9f), 3);
  // It starts from far below, and never comes into the picture.
  Set("low_mid_gain", 0.0f);
  Set("low_shape", 4.0f);
  Set("low_freq", 4000.0f);
  EXPECT_EQ(across(-16.0f), 0);
}

TEST_F(SceneTest, TheMouseShowsWhatAMovingBandDoes) {
  auto& hint = Find<juce::Label>("hint");
  Set("low_mid_freq", 1000.0f);
  Set("low_mid_range", -12.0f);
  Set("low_mid_threshold", -40.0f);
  const juce::Point<float> below{scene.X(1000.0f) + 12.0f, scene.Y(-6.0f)};
  EXPECT_FALSE(Shows(1, below));
  EXPECT_TRUE(hint.getText().contains("-12.00 dB when loud")) << hint.getText();
  Set("low_mid_freq", 10000.0f);
  Set("low_mid_channel", 2.0f);
  Set("low_mid_gain", -17.99f);
  AsMouse().mouseMove(Mouse(scene, scene.At(1)));
  EXPECT_LE(juce::GlyphArrangement::getStringWidth(hint.getFont(), hint.getText()),
            static_cast<float>(hint.getWidth()));
  Set("low_mid_freq", 1000.0f);
  Set("low_mid_channel", 0.0f);
  Set("low_mid_gain", 0.0f);
  auto tone = Tone(1000.0f, 0.5f, 0.3f);
  Play(tone);
  EXPECT_TRUE(Shows(1, below));
  // And puts it back where it neither is nor goes anywhere.
  AsMouse().mouseDoubleClick(Mouse(scene, scene.At(1)));
  EXPECT_EQ(Value("low_mid_range"), 0.0f);
}

TEST_F(SceneTest, AWindowOpenedInSilenceIsAtRest) {
  Set("low_mid_freq", 1000.0f);
  Set("low_mid_range", -12.0f);
  Set("low_mid_threshold", -40.0f);
  auto tone = Tone(1000.0f, 0.5f, 0.3f);
  Play(tone);
  Close();
  editor.reset(plugin->createEditorAndMakeActive());
  auto& other = Find<Scene>("scene");
  other.timerCallback();
  EXPECT_NEAR(other.CurveDb(StereoPart::kMid, 1000.0f), 0.0f, 0.01f);
}

TEST_F(SceneTest, ARangeIsForWhatHasAGainAndAThresholdForWhatHasARange) {
  const auto lit = [&](const char* id) {
    return Pixels(Picture(*Find(id).getParentComponent()), Theme().blue) > 20;
  };
  for (const auto& ids : kBands) {
    EXPECT_FALSE(lit(ids.threshold)) << ids.name;
    Set(ids.range, 6.0f);
    EXPECT_TRUE(lit(ids.threshold)) << ids.name;
  }
  Set("low_shape", 2.0f);
  EXPECT_FALSE(lit("low_threshold"));
  EXPECT_FALSE(lit("low_range"));
}

TEST_F(SceneTest, EachGoesWithTheMouse) {
  for (size_t i = 0; i < kBands.size(); ++i) {
    const auto& ids = kBands[i];
    const float hz = Value(ids.freq);
    const juce::Point<float> by(scene.X(1.5f * hz) - scene.X(hz), Down(5.0f));
    const auto was = scene.At(i);
    Drag(scene.At(i), by);
    EXPECT_NEAR(Value(ids.freq), 1.5f * hz, 0.02f * hz) << ids.name;
    // A shelf has only half its gain there.
    EXPECT_NEAR(Value(ids.gain), ids.shape == nullptr ? -5.0f : -10.0f, 0.1f) << ids.name;
    EXPECT_LT(scene.At(i).getDistanceFrom(was + by), 6.0f) << ids.name;
    Drag(scene.At(i), {-3000.0f, -3000.0f});
    EXPECT_EQ(Value(ids.freq), 20.0f);
    EXPECT_EQ(Value(ids.gain), 18.0f);
    Set(ids.freq, hz);
    Set(ids.gain, 0.0f);
  }
}

TEST_F(SceneTest, DraggingACutBendsItsCorner) {
  Set("low_shape", 3.0f);
  const float up = scene.CurveDb(StereoPart::kMid, 100.0f);
  Drag(scene.At(0), {0.0f, -Down(9.0f)});
  EXPECT_NEAR(scene.CurveDb(StereoPart::kMid, 100.0f), up + 9.0f, 0.2f);
  EXPECT_EQ(Value("low_gain"), 0.0f);
  Drag(scene.At(0), {0.0f, 3000.0f});
  EXPECT_EQ(Value("low_width"), 4.0f);
}

TEST_F(SceneTest, ScrollingWidensItsBand) {
  Scroll(scene.At(1), 0.5f);
  EXPECT_NEAR(Value("low_mid_width"), std::numbers::sqrt2_v<float>, 0.01f);
  Scroll(scene.At(1), -0.5f);
  Scroll(scene.At(1), -0.5f);
  EXPECT_NEAR(Value("low_mid_width"), 1.0f / std::numbers::sqrt2_v<float>, 0.01f);
  for (int i = 0; i < 20; ++i) Scroll(scene.At(1), -1.0f);
  EXPECT_NEAR(Value("low_mid_width"), 0.1f, 1e-4f);
  Scroll({scene.X(1000.0f), scene.Y(-20.0f)}, 1.0f);  // On nothing.
  EXPECT_EQ(Value("high_mid_width"), 1.0f);
}

TEST_F(SceneTest, ADoubleClickPutsItBack) {
  Set("high_mid_freq", 3000.0f);
  Set("high_mid_gain", 9.0f);
  Set("high_mid_width", 3.0f);
  Set("low_gain", 3.0f);
  AsMouse().mouseDoubleClick(Mouse(scene, scene.At(2)));
  EXPECT_NEAR(Value("high_mid_freq"), 2500.0f, 1.0f);
  EXPECT_NEAR(Value("high_mid_gain"), 0.0f, 1e-4f);
  EXPECT_NEAR(Value("high_mid_width"), 1.0f, 1e-3f);
  EXPECT_NEAR(Value("low_gain"), 3.0f, 1e-4f);
}

TEST_F(SceneTest, ADragIsOneGestureOfWhatItMoves) {
  const auto seen = [&](const char* id) {
    Recorder recorder;
    Parameter(id).addListener(&recorder);
    Drag(scene.At(0), {20.0f, 20.0f});
    Parameter(id).removeListener(&recorder);
    return recorder.log;
  };
  EXPECT_EQ(seen("low_freq"), "(v)");
  EXPECT_EQ(seen("low_gain"), "(v)");
  EXPECT_EQ(seen("low_width"), "");
  Set("low_shape", 2.0f);
  EXPECT_EQ(seen("low_gain"), "");
  EXPECT_EQ(seen("low_width"), "(v)");
}

TEST_F(SceneTest, ASecondFingerOrAHostLeavesADragWhole) {
  Recorder first, second;
  Parameter("low_mid_gain").addListener(&first);
  Parameter("high_mid_gain").addListener(&second);
  const auto point = scene.At(1);
  AsMouse().mouseDown(Mouse(scene, point));
  AsMouse().mouseDown(Mouse(scene, scene.At(2)));
  AsMouse().mouseDown(Mouse(scene, {1.0f, 1.0f}));  // On nothing.
  AsMouse().mouseMove(Mouse(scene, scene.At(2)));
  AsMouse().mouseExit(Mouse(scene, {}));
  Scroll(scene.At(2), 1.0f);
  AsMouse().mouseUp(Mouse(scene, point));
  Parameter("low_mid_gain").removeListener(&first);
  Parameter("high_mid_gain").removeListener(&second);
  EXPECT_EQ(first.log, "()");
  EXPECT_EQ(second.log, "");
  EXPECT_EQ(Value("high_mid_width"), 1.0f);
  // Automation can make it a cut in the middle of a drag.
  Recorder gain, width;
  Parameter("low_gain").addListener(&gain);
  Parameter("low_width").addListener(&width);
  AsMouse().mouseDown(Mouse(scene, scene.At(0)));
  Set("low_shape", 2.0f);
  AsMouse().mouseUp(Mouse(scene, scene.At(0)));
  Parameter("low_gain").removeListener(&gain);
  Parameter("low_width").removeListener(&width);
  EXPECT_EQ(gain.log, "()");
  EXPECT_EQ(width.log, "");
}

TEST_F(SceneTest, ClosingTheWindowEndsADrag) {
  Recorder recorder;
  Parameter("high_freq").addListener(&recorder);
  AsMouse().mouseDown(Mouse(scene, scene.At(3)));
  Close();
  Parameter("high_freq").removeListener(&recorder);
  EXPECT_EQ(recorder.log, "()");
}

TEST_F(SceneTest, TheNearestIsTheOneThatMoves) {
  Set("low_mid_freq", 1000.0f);
  Set("high_mid_freq", 1100.0f);
  Drag(scene.At(1).translated(-6.0f, 0.0f), {0.0f, Down(3.0f)});
  EXPECT_NEAR(Value("low_mid_gain"), -3.0f, 0.1f);
  EXPECT_EQ(Value("high_mid_gain"), 0.0f);
}

TEST_F(SceneTest, TheHintSaysWhatTheMouseIsOver) {
  auto& hint = Find<juce::Label>("hint");
  EXPECT_TRUE(hint.getText().startsWith("Drag a point")) << hint.getText();
  AsMouse().mouseMove(Mouse(scene, scene.At(1)));
  EXPECT_TRUE(hint.getText().startsWith("Low Mid 400 Hz")) << hint.getText();
  EXPECT_TRUE(hint.getText().contains("0.00 dB")) << hint.getText();
  EXPECT_LE(juce::GlyphArrangement::getStringWidth(hint.getFont(), hint.getText()),
            static_cast<float>(hint.getWidth()));
  Set("low_shape", 2.0f);
  AsMouse().mouseMove(Mouse(scene, scene.At(0)));
  EXPECT_FALSE(hint.getText().contains("dB")) << "A cut has no gain: " << hint.getText();
  Set("high_mid_channel", 2.0f);
  Set("high_mid_gain", -17.99f);
  AsMouse().mouseMove(Mouse(scene, scene.At(2)));
  EXPECT_TRUE(hint.getText().startsWith("High Mid (Side) 2.50 kHz")) << hint.getText();
  Set("high_mid_channel", 1.0f);
  AsMouse().mouseMove(Mouse(scene, scene.At(2)));
  EXPECT_TRUE(hint.getText().startsWith("High Mid (Mid) 2.50 kHz")) << hint.getText();
  Set("high_mid_channel", 2.0f);
  AsMouse().mouseMove(Mouse(scene, scene.At(2)));
  EXPECT_LE(juce::GlyphArrangement::getStringWidth(hint.getFont(), hint.getText()),
            static_cast<float>(hint.getWidth()));
  AsMouse().mouseExit(Mouse(scene, {}));
  EXPECT_TRUE(hint.getText().startsWith("Drag a point"));
  EXPECT_FALSE(AsMouse().hitTest(juce::roundToInt(scene.X(1000.0f)), 10));
}

TEST_F(SceneTest, ACutHasNoUseForItsGain) {
  for (const juce::String id : {"low", "high"}) {
    auto& gain = *Find(id + "_gain").getParentComponent();
    Set(id + "_gain", 9.0f);
    const auto lit = [&] { return Pixels(Picture(gain), Theme().blue); };
    EXPECT_GT(lit(), 50);
    for (float cut : {2.0f, 3.0f, 4.0f}) {
      Set(id + "_shape", cut);
      EXPECT_EQ(lit(), 0) << id;
    }
    Set(id + "_shape", 0.0f);
    EXPECT_GT(lit(), 50);
  }
}

// As it is under About, where working it out would be for nobody.
TEST_F(SceneTest, TheSpectrumWaitsWhileHidden) {
  constexpr size_t kLow = 48, kHigh = 84;  // 320 Hz and 2.56 kHz.
  auto low = Tone(320.0f, 0.5f, 0.3f), high = Tone(2560.0f, 0.5f, 3.0f);
  Play(low);
  EXPECT_GT(scene.spectrum().db()[kLow], -20.0f);
  scene.setVisible(false);
  Play(high);
  EXPECT_LT(scene.spectrum().db()[kHigh], -40.0f);
  // Back to what there is now, with nothing left of what there was.
  scene.setVisible(true);
  scene.timerCallback();
  EXPECT_LT(scene.spectrum().db()[kLow], -60.0f);
  EXPECT_GT(scene.spectrum().db()[kHigh], -20.0f);
  // Or with nothing at all, if a host has long stopped.
  scene.setVisible(false);
  Play(low);
  for (int i = 0; i < 90; ++i) scene.timerCallback();
  scene.setVisible(true);
  scene.timerCallback();
  for (float db : scene.spectrum().db()) EXPECT_EQ(db, audio::Spectrum::kFloorDb);
}

// After the filters, so a player sees what was done to it.
TEST_F(SceneTest, TheSpectrumIsWhatComesOut) {
  const auto level = [&] {
    auto tone = Tone(2500.0f, 0.01f, 0.5f);
    Play(tone);
    return scene.spectrum().db()[84];  // 2.56 kHz.
  };
  const float before = level();
  Set("high_mid_gain", 12.0f);
  EXPECT_NEAR(level(), before + 12.0f, 0.5f);
}

TEST_F(SceneTest, OneThatIsOffIsHollow) {
  const auto colour = [&](float out) {
    const auto at = scene.At(1).translated(out, 0.0f).toInt();
    return Picture(scene).getPixelAt(at.x, at.y);
  };
  const float ring = Scene::kPoint / 2.0f - 1.0f;
  EXPECT_LT(Apart(colour(0.0f), kBandColours[1]), 0.05f);
  Set("low_mid_on", 0.0f);
  EXPECT_LT(Apart(colour(0.0f), kPaper), 0.05f);
  EXPECT_LT(Apart(colour(ring), kBandColours[1]), 0.15f);
}

// So that a drag shows what it does, though nobody can hear it yet.
TEST_F(SceneTest, OneThatIsOffIsWhereItWouldBe) {
  Set("low_mid_on", 0.0f);
  const auto was = scene.At(1);
  Drag(was, {0.0f, Down(5.0f)});
  EXPECT_NEAR(Value("low_mid_gain"), -5.0f, 0.1f);
  EXPECT_NEAR(scene.CurveDb(StereoPart::kMid, 400.0f), 0.0f, 0.01f);
  const auto off = scene.At(1);
  EXPECT_NEAR(off.y, was.y + Down(5.0f), 1.0f);
  Set("low_mid_on", 1.0f);
  EXPECT_NEAR(scene.At(1).y, off.y, 0.01f);
}

TEST_F(SceneTest, TheMouseShowsHowWideABellIs) {
  Set("low_mid_width", 2.0f);
  Set("low_mid_gain", 6.0f);
  // Above what the band does there, which shows too.
  const auto shows = [&](float hz) { return Shows(1, {scene.X(hz), scene.At(1).y}); };
  EXPECT_TRUE(shows(400.0f / 1.9f));
  EXPECT_TRUE(shows(400.0f * 1.9f));
  EXPECT_FALSE(shows(400.0f / 2.2f));
  EXPECT_FALSE(shows(400.0f * 2.2f));
  // The sharpness of a shelf's corner isn't between two frequencies.
  Set("low_gain", 6.0f);
  EXPECT_FALSE(Shows(0, {scene.X(180.0f), scene.At(0).y}));
}

TEST_F(SceneTest, WhatTheMouseShowsStaysOnThePlot) {
  Set("high_mid_freq", 15000.0f);
  Set("high_mid_width", 4.0f);
  Set("high_mid_gain", 6.0f);
  EXPECT_TRUE(Shows(2, {scene.X(19000.0f), scene.At(2).y}));
  EXPECT_FALSE(Shows(2, {scene.X(20000.0f) + 10.0f, scene.At(2).y}));
  // A cut goes on down for ever, but not over the frequencies.
  Set("low_shape", 3.0f);
  Set("low_freq", 80.0f);
  const float ground = static_cast<float>(scene.getHeight()) - 32.0f;
  EXPECT_TRUE(Shows(0, {scene.X(22.0f), ground - 4.0f}));
  EXPECT_FALSE(Shows(0, {scene.X(22.0f), ground + 4.0f}));
}

TEST_F(SceneTest, TheMouseShowsWhatABandDoesByItself) {
  Set("low_mid_gain", 12.0f);
  Set("high_mid_gain", -12.0f);
  for (float on : {1.0f, 0.0f}) {
    Set("low_mid_on", on);
    EXPECT_TRUE(Shows(1, {scene.X(370.0f), scene.Y(3.0f)}));
    EXPECT_FALSE(Shows(1, {scene.X(370.0f), scene.Y(-3.0f)}));
    EXPECT_FALSE(Shows(1, {scene.X(2300.0f), scene.Y(-3.0f)}));
  }
}

TEST_F(SceneTest, TheOneUnderTheMouseIsOnTop) {
  Set("low_mid_freq", 1000.0f);
  Set("high_mid_freq", 1100.0f);
  AsMouse().mouseMove(Mouse(scene, scene.At(1).translated(-4.0f, 0.0f)));
  const auto between = ((scene.At(1) + scene.At(2)) / 2.0f).toInt();
  EXPECT_LT(Apart(Picture(scene).getPixelAt(between.x, between.y), kBandColours[1]), 0.05f);
}

TEST_F(SceneTest, EachBandHasAColourOnItsPointAndItsCard) {
  const auto picture = Picture(scene);
  for (size_t i = 0; i < kBands.size(); ++i) {
    const auto at = scene.At(i).toInt();
    EXPECT_LT(Apart(picture.getPixelAt(at.x, at.y), kBandColours[i]), 0.05f) << kBands[i].name;
    auto* card = Find(kBands[i].freq).findParentComponentOfClass<audio::Section>();
    ASSERT_NE(card, nullptr);
    EXPECT_GT(Pixels(Picture(*card), kBandColours[i]), 20) << kBands[i].name;
  }
}

TEST_F(SceneTest, OnlyADotMovesACardsTitle) {
  constexpr int kEdge = 2 * audio::kPad;
  const auto starts = [&](const juce::String& id) {
    auto* card = Find(id).findParentComponentOfClass<audio::Section>();
    const auto title =
        Picture(*card).getClippedImage({kEdge - 4, audio::kPad, 80, audio::kTextRow});
    for (int x = 0; x < title.getWidth(); ++x)
      for (int y = 0; y < title.getHeight(); ++y)
        if (Apart(title.getPixelAt(x, y), Theme().muted) < 0.25f) return x - 4;
    return -1;
  };
  EXPECT_LE(starts(kOutput), 3);
  EXPECT_GE(starts(kOutput), 0);
  EXPECT_GE(starts(kBands[1].freq), audio::look::kGrid + 2);
}

// As the common kinds of colour blindness have it, by Machado's matrices, on paper.
TEST_F(SceneTest, TheColoursCanBeToldApart) {
  using Rows = std::array<std::array<float, 3>, 3>;
  constexpr Rows kAll{{{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}}};
  constexpr Rows kNoRed{
      {{0.152f, 1.053f, -0.205f}, {0.115f, 0.786f, 0.099f}, {-0.004f, -0.048f, 1.052f}}};
  constexpr Rows kNoGreen{
      {{0.367f, 0.861f, -0.228f}, {0.280f, 0.673f, 0.047f}, {-0.012f, 0.043f, 0.969f}}};
  const auto light = [](float x) {
    return x <= 0.04045f ? x / 12.92f : std::pow((x + 0.055f) / 1.055f, 2.4f);
  };
  // In CIE Lab.
  const auto seen = [&](juce::Colour colour, const Rows& rows) {
    const std::array in{light(colour.getFloatRed()), light(colour.getFloatGreen()),
                        light(colour.getFloatBlue())};
    std::array<float, 3> c{};
    for (size_t i = 0; i < 3; ++i)
      c[i] = std::clamp(rows[i][0] * in[0] + rows[i][1] * in[1] + rows[i][2] * in[2], 0.0f, 1.0f);
    const auto root = [](float t) {
      return t > 0.008856f ? std::cbrt(t) : 7.787f * t + 16.0f / 116.0f;
    };
    const float x = root((0.4124f * c[0] + 0.3576f * c[1] + 0.1805f * c[2]) / 0.9505f);
    const float y = root(0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2]);
    const float z = root((0.0193f * c[0] + 0.1192f * c[1] + 0.9505f * c[2]) / 1.089f);
    return std::array{116.0f * y - 16.0f, 500.0f * (x - y), 200.0f * (y - z)};
  };
  for (const auto& rows : {kAll, kNoRed, kNoGreen})
    for (size_t i = 0; i < kBandColours.size(); ++i)
      for (size_t j = 0; j < i; ++j) {
        const auto a = seen(kBandColours[i], rows), b = seen(kBandColours[j], rows);
        EXPECT_GT(std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]), 18.0f) << i << " and " << j;
      }
  const auto picture = Picture(scene);
  const auto bare =
      picture.getPixelAt(juce::roundToInt(scene.X(700.0f)), juce::roundToInt(scene.Y(9.0f)));
  const auto lit = [&](juce::Colour colour) {
    return std::pow((seen(colour, kAll)[0] + 16.0f) / 116.0f, 3.0f) + 0.05f;
  };
  for (const auto& colour : kBandColours) EXPECT_GE(lit(bare) / lit(colour), 3.0f);
}

TEST_F(SceneTest, NothingIsDrawnAgainUntilSomethingMoves) {
  const auto areas = std::make_shared<audio::testing::RepaintRecorder::Areas>();
  scene.timerCallback();
  scene.setCachedComponentImage(new audio::testing::RepaintRecorder(scene.getLocalBounds(), areas));
  areas->clear();
  scene.timerCallback();
  EXPECT_TRUE(areas->isEmpty());
  Set("low_gain", 2.0f);
  EXPECT_FALSE(areas->isEmpty());
  areas->clear();
  AsMouse().mouseMove(Mouse(scene, scene.At(1)));
  EXPECT_FALSE(areas->isEmpty());
  areas->clear();
  AsMouse().mouseExit(Mouse(scene, {}));
  EXPECT_FALSE(areas->isEmpty());
  areas->clear();
  auto tone = Tone(1000.0f, 0.1f, 0.1f);
  Play(tone);
  EXPECT_FALSE(areas->isEmpty());
  areas->clear();
  // A host may change its rate with the window open, and the top of the curve with it.
  plugin->setRateAndBufferSizeDetails(96000.0, 1600);
  scene.timerCallback();
  EXPECT_FALSE(areas->isEmpty());
  scene.setCachedComponentImage(nullptr);
}

TEST_F(SceneTest, ItRingsForAsLongAsItSays) {
  EXPECT_LT(plugin->getTailLengthSeconds(), 0.3);
  Set("low_shape", 0.0f);
  Set("low_freq", 30.0f);
  Set("low_width", 0.1f);
  Set("low_gain", 18.0f);
  EXPECT_GT(plugin->getTailLengthSeconds(), 1.0);
}

TEST_F(SceneTest, ItsMarkIsTwoHalvesWithACurveBetween) {
  const auto mark = Picture(Find("brand"), 2.0f).getClippedImage(audio::Brand::Mark() * 2);
  const auto at = [&](float x, float y) {
    return mark.getPixelAt(juce::roundToInt(x * static_cast<float>(mark.getWidth())),
                           juce::roundToInt(y * static_cast<float>(mark.getHeight())));
  };
  EXPECT_EQ(Pieces(mark), 2);
  EXPECT_EQ(at(0.3f, 0.3f), Theme().ink);
  EXPECT_EQ(at(0.58f, 0.7f), Theme().ink);
  EXPECT_EQ(at(0.15f, 0.6f).getAlpha(), 0);
  EXPECT_EQ(at(0.58f, 0.36f).getAlpha(), 0);
}

TEST_F(SceneTest, AClickPressesTheLayersTogetherForAWhile) {
  // From the top of the first to the bottom of the last, at one side.
  const auto thick = [](float poked) {
    juce::Image image(juce::Image::ARGB, 800, 600, true);
    juce::Graphics g(image);
    AboutPoster().draw(g, image.getBounds().toFloat(), {.poked = poked});
    int first = 600, last = 0;
    for (int y = 0; y < 600; ++y)
      for (const auto& colour : kBandColours)
        if (image.getPixelAt(550, y) == colour) first = std::min(first, y), last = y;
    return last - first;
  };
  const int rest = thick(1000.0f);
  EXPECT_GT(rest, 40);
  EXPECT_LT(thick(0.6f), rest * 3 / 4);
  EXPECT_EQ(thick(3.0f), rest);
}

// For the README, and for looking at.
TEST_F(SceneTest, Pictures) {
  Save("initial");
  std::mt19937 random(4);
  std::normal_distribution<float> normal(0.0f, 0.05f);
  std::vector<float> music(2 * kRate);
  double a = 0.0, b = 0.0, c = 0.0;
  for (size_t i = 0; i < music.size(); ++i) {
    const double white = normal(random);
    a = 0.99765 * a + white * 0.0990460;
    b = 0.96300 * b + white * 0.2965164;
    c = 0.57000 * c + white * 1.0526913;
    double notes = 0.0;
    for (float hz : {55.0f, 110.0f, 220.0f, 277.2f, 329.6f, 659.3f, 1108.7f})
      notes += 0.04 * std::sin(2.0 * std::numbers::pi * hz * static_cast<double>(i) / kRate);
    music[i] = static_cast<float>(0.6 * (a + b + c + white * 0.1848) + notes);
  }
  Set("low_shape", 3.0f);
  Set("low_freq", 60.0f);
  Set("low_mid_freq", 280.0f);
  Set("low_mid_gain", -6.0f);
  Set("low_mid_width", 1.6f);
  Set("high_mid_freq", 3000.0f);
  Set("high_mid_gain", 6.0f);
  Set("high_mid_width", 0.8f);
  Set("high_freq", 10000.0f);
  Set("high_gain", 5.0f);
  Play(music);
  AsMouse().mouseMove(Mouse(scene, scene.At(2)));
  Save("working");
  Set("high_on", 0.0f);
  Set("high_mid_width", 0.1f);
  Set("high_mid_gain", 18.0f);
  Set("low_mid_width", 4.0f);
  AsMouse().mouseMove(Mouse(scene, scene.At(1)));
  Save("extremes");
  AsMouse().mouseExit(Mouse(scene, {}));
  Set("high_on", 1.0f);
  Set("high_channel", 2.0f);
  Set("low_channel", 2.0f);
  Set("low_freq", 150.0f);
  Set("low_mid_width", 1.6f);
  Set("high_mid_channel", 1.0f);
  Set("high_mid_width", 0.8f);
  Set("high_mid_gain", 4.0f);
  Save("sides");
  Set("high_mid_range", -12.0f);
  Set("high_mid_threshold", -40.0f);
  Set("low_mid_range", 6.0f);
  Play(music);
  Save("dynamic");
}

}  // namespace
}  // namespace panini
