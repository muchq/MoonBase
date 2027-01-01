#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <cstdlib>
#include <memory>
#include <utility>
#include <vector>

#include "domains/media/apps/multienvelope/drawn.h"
#include "domains/media/apps/multienvelope/parameters.h"
#include "domains/media/libs/audio/plugin/plugin.h"
#include "domains/media/libs/audio/testing/play_head.h"
#include "domains/media/libs/audio/testing/plugin_test.h"

namespace multienvelope {
namespace {

using audio::testing::kRate;

// The channels of the first of each, after the silent pair.
constexpr int kEnvelope1 = 2, kLfo1 = 2 + static_cast<int>(kEnvelopes);

class ModulatorTest : public audio::testing::PluginTest {
 protected:
  void Set(const juce::String& id, float value) {
    auto& parameter = Parameter(id);
    parameter.setValueNotifyingHost(parameter.convertTo0to1(value));
  }

  // What came out as MIDI: the sample and value of each change of `controller`.
  using Changes = std::vector<std::pair<int, int>>;
  Changes Sent(int samples, int controller, juce::MidiBuffer midi = {}, bool bypassed = false) {
    juce::AudioBuffer<float> audio(plugin->getTotalNumOutputChannels(), samples);
    bypassed ? plugin->processBlockBypassed(audio, midi) : plugin->processBlock(audio, midi);
    Changes changes;
    for (const auto event : midi) {
      const auto message = event.getMessage();
      EXPECT_TRUE(message.isController()) << message.getDescription();
      EXPECT_EQ(message.getChannel(), 1);
      if (message.isControllerOfType(controller))
        changes.emplace_back(event.samplePosition, message.getControllerValue());
    }
    return changes;
  }

  audio::Presets& presets() { return dynamic_cast<audio::Plugin&>(*plugin).presets(); }
  void Draw(size_t output, const Shape& shape) {
    Shapes shapes = Read(presets().attachment().data);
    shapes[output] = shape;
    presets().Attach({"shapes", Written(shapes)});
  }
};

TEST_F(ModulatorTest, ItsOwnSoundIsSilence) {
  const auto audio = Render(kRate, At(0, Note()));
  EXPECT_EQ(audio.getMagnitude(0, 0, kRate), 0.0f);
  EXPECT_EQ(audio.getMagnitude(1, 0, kRate), 0.0f);
  EXPECT_GT(audio.getMagnitude(kEnvelope1, 0, kRate), 0.9f);
}

TEST_F(ModulatorTest, EveryOutputHasAChannelNamedForIt) {
  ASSERT_EQ(plugin->getBusCount(false), 1 + static_cast<int>(kOutputs));
  EXPECT_EQ(plugin->getBusCount(true), 0);
  for (size_t i = 0; i < kOutputs; ++i) {
    const auto* const bus = plugin->getBus(false, static_cast<int>(i) + 1);
    EXPECT_EQ(bus->getName(), NameOf(i));
    EXPECT_EQ(bus->getNumberOfChannels(), 1);
  }
  EXPECT_EQ(NameOf(0), "Envelope 1");
  EXPECT_EQ(NameOf(kOutputs - 1), "LFO 4");
}

TEST_F(ModulatorTest, AnEnvelopeStartsOnItsNotesSample) {
  const auto audio = Render(512, At(300, Note()));
  for (size_t i = 0; i < kEnvelopes; ++i) {
    const int channel = kEnvelope1 + static_cast<int>(i);
    EXPECT_EQ(audio.getMagnitude(channel, 0, 300), 0.0f);
    EXPECT_GT(audio.getSample(channel, 301), 0.0f);
  }
}

TEST_F(ModulatorTest, AnEnvelopeHoldsForTheKeyAndFallsAfterIt) {
  Set(id::kEnvelope[0].sustain, 0.6f);
  const auto held = Render(kRate, At(0, Note()));
  EXPECT_NEAR(held.getMagnitude(kEnvelope1, 0, kRate), 1.0f, 0.01f);
  EXPECT_NEAR(held.getSample(kEnvelope1, kRate - 1), 0.6f, 0.01f);
  const auto let_go = Render(kRate, At(0, juce::MidiMessage::noteOff(1, 60)));
  EXPECT_EQ(let_go.getSample(kEnvelope1, kRate - 1), 0.0f);
}

TEST_F(ModulatorTest, ItsAmountAndWayScaleWhatGoesOut) {
  Set(id::kEnvelope[0].sustain, 1.0f);
  Set(id::kEnvelope[0].amount, 0.5f);
  EXPECT_NEAR(Render(kRate, At(0, Note())).getSample(kEnvelope1, kRate - 1), 0.5f, 0.01f);
  Set(id::kEnvelope[0].way, 1.0f);
  plugin->reset();
  EXPECT_EQ(Render(512).getSample(kEnvelope1, 511), 1.0f) << "At rest";
  EXPECT_NEAR(Render(kRate, At(0, Note())).getSample(kEnvelope1, kRate - 1), 0.5f, 0.01f);
}

TEST_F(ModulatorTest, AnLfoRunsWithoutANote) {
  const auto audio = Render(kRate);
  float low = 0.0f, high = 0.0f;
  for (int i = 0; i < kRate; ++i) {
    low = std::min(low, audio.getSample(kLfo1, i));
    high = std::max(high, audio.getSample(kLfo1, i));
  }
  EXPECT_NEAR(low, -1.0f, 0.01f);
  EXPECT_NEAR(high, 1.0f, 0.01f);
  Set(id::kLfo[0].polarity, 1.0f);
  const auto one_way = Render(kRate);
  for (int i = 0; i < kRate; ++i) ASSERT_GE(one_way.getSample(kLfo1, i), 0.0f);
}

TEST_F(ModulatorTest, BlockSizeDoesNotChangeWhatGoesOut) {
  Set(id::kLfo[1].shape, static_cast<float>(Wave::kChaos));
  Set(id::kLfo[2].shape, static_cast<float>(Wave::kRandom));
  Set(id::kLfo[2].rate, 40.0f);
  const auto whole = Render(2048, At(100, Note()));
  plugin->reset();
  Render(100);
  const auto first = Render(1, At(0, Note()));
  const auto rest = Render(1947);
  for (int c = 0; c < whole.getNumChannels(); ++c) {
    EXPECT_EQ(whole.getSample(c, 100), first.getSample(c, 0));
    for (int i = 0; i < 1947; ++i)
      ASSERT_EQ(whole.getSample(c, 101 + i), rest.getSample(c, i)) << c << " " << i;
  }
}

// Wherever playback starts and whatever the host's blocks.
TEST_F(ModulatorTest, ASyncedLfoFollowsTheSong) {
  audio::testing::PlayHead host;
  plugin->setPlayHead(&host);
  auto& sync = dynamic_cast<juce::AudioParameterChoice&>(Parameter(id::kLfo[0].sync));
  // A second from beat 8, after a run-up from `from`.
  const auto beat = [&](double from, int block) {
    plugin->reset();
    std::vector<float> out;
    const double quarter = 60.0 / 150.0 * kRate;
    const int start = juce::roundToInt((8.0 - from) * quarter);
    for (int at = 0; at < start + kRate; at += block) {
      host.Play(150.0, from + at / quarter);
      const auto audio = Render(block);
      for (int i = 0; i < block; ++i)
        if (at + i >= start && at + i < start + kRate) out.push_back(audio.getSample(kLfo1, i));
    }
    return out;
  };
  const auto apart = [&](const std::vector<float>& a, const std::vector<float>& b) {
    float most = 0.0f;
    for (size_t i = 0; i < a.size(); ++i) most = std::max(most, std::abs(a[i] - b[i]));
    return most;
  };
  EXPECT_GT(apart(beat(5.0, 512), beat(7.3, 77)), 0.05f);
  sync = sync.choices.indexOf("1/4 dotted");
  auto& shape = dynamic_cast<juce::AudioParameterChoice&>(Parameter(id::kLfo[0].shape));
  for (int i = 0; i < shape.choices.size(); ++i) {
    // Chaos starts again wherever the song does.
    if (static_cast<Wave>(i) == Wave::kChaos) continue;
    shape = i;
    // A step may land a sample apart, and it is rounded over a few hundred.
    EXPECT_LT(apart(beat(5.0, 512), beat(7.3, 77)), 0.02f) << shape.getCurrentChoiceName();
    EXPECT_LT(apart(beat(5.0, 512), beat(8.0, 512)), 0.02f) << shape.getCurrentChoiceName();
  }
}

TEST_F(ModulatorTest, AHostCanTurnAnOutputOff) {
  Set(id::kEnvelope[1].sustain, 0.25f);
  auto layout = plugin->getBusesLayout();
  layout.outputBuses.getReference(1) = juce::AudioChannelSet::disabled();
  ASSERT_TRUE(plugin->setBusesLayout(layout));
  plugin->prepareToPlay(kRate, 512);
  ASSERT_EQ(plugin->getTotalNumOutputChannels(), 1 + static_cast<int>(kOutputs));
  // The second envelope is where the first was.
  EXPECT_NEAR(Render(kRate, At(0, Note())).getSample(kEnvelope1, kRate - 1), 0.25f, 0.01f);
}

TEST_F(ModulatorTest, WithNoControllerItSendsNothingAndPassesNothingOn) {
  juce::AudioBuffer<float> audio(plugin->getTotalNumOutputChannels(), 512);
  auto midi = At(0, Note());
  plugin->processBlock(audio, midi);
  EXPECT_TRUE(midi.isEmpty());
  EXPECT_TRUE(plugin->producesMidi());
}

TEST_F(ModulatorTest, AnEnvelopeWithAControllerSendsItsLevel) {
  Set(id::kEnvelope[0].cc, 74.0f);
  Set(id::kEnvelope[0].attack, 0.05f);
  Set(id::kEnvelope[0].sustain, 1.0f);
  EXPECT_EQ(Sent(480, 74), (Changes{{0, 0}})) << "Where it is, to begin with";
  const auto rise = Sent(4800, 74, At(0, Note()));
  ASSERT_GT(rise.size(), 40u);
  for (size_t i = 1; i < rise.size(); ++i) {
    EXPECT_GT(rise[i].second, rise[i - 1].second);
    EXPECT_GE(rise[i].first - rise[i - 1].first, 48) << "A millisecond apart at least";
  }
  EXPECT_EQ(rise.back().second, 127);
  EXPECT_TRUE(Sent(4800, 74).empty()) << "Held, it has nothing new to say";
}

TEST_F(ModulatorTest, AnLfoWithAControllerSwingsRoundTheMiddle) {
  Set(id::kLfo[0].cc, 1.0f);
  Set(id::kLfo[0].shape, static_cast<float>(Wave::kSquare));
  int low = 127, high = 0;
  for (const auto& [sample, value] : Sent(kRate, 1)) {
    low = std::min(low, value);
    high = std::max(high, value);
  }
  EXPECT_EQ(low, 0);
  EXPECT_EQ(high, 127);
  Set(id::kLfo[0].amount, 0.0f);
  Render(kRate);
  EXPECT_EQ(Sent(kRate, 1), Changes{}) << "Already in the middle";
  Set(id::kLfo[0].cc, 2.0f);
  EXPECT_EQ(Sent(480, 2), (Changes{{0, 64}}));
}

// JUCE's wrappers add the bypass and call this in place of processBlock.
TEST_F(ModulatorTest, BypassedItSendsEverythingToRestAndPlaysOn) {
  Set(id::kEnvelope[0].cc, 74.0f);
  Set(id::kLfo[0].cc, 1.0f);
  Set(id::kLfo[0].shape, static_cast<float>(Wave::kSquare));
  Render(kRate / 10, At(0, Note()));
  juce::AudioBuffer<float> audio(plugin->getTotalNumOutputChannels(), 4800);
  juce::MidiBuffer midi;
  plugin->processBlockBypassed(audio, midi);
  EXPECT_EQ(audio.getMagnitude(0, 4800), 0.0f);
  std::vector<std::pair<int, int>> sent;
  for (const auto event : midi)
    sent.emplace_back(event.getMessage().getControllerNumber(),
                      event.getMessage().getControllerValue());
  EXPECT_EQ(sent, (std::vector<std::pair<int, int>>{{74, 0}, {1, 64}}));
  EXPECT_TRUE(Sent(4800, 74, At(0, juce::MidiMessage::noteOff(1, 60)), true).empty());
  Render(kRate);
  EXPECT_EQ(Render(512).getMagnitude(kEnvelope1, 0, 512), 0.0f) << "The key came up";
}

// Where each rests is not always nothing.
TEST_F(ModulatorTest, BypassedAnEnvelopeThatRestsHighIsSentThere) {
  Set(id::kEnvelope[0].cc, 7.0f);
  Set(id::kEnvelope[0].way, 1.0f);  // Down: it rests at the top.
  Set(id::kEnvelope[1].cc, 8.0f);
  Set(id::kEnvelope[1].shape, 1.0f);
  Draw(1, Shape({{0.0f, 0.0f}, {1.0f, 0.75f}}));
  Set(id::kLfo[0].cc, 9.0f);
  Set(id::kLfo[0].polarity, 1.0f);
  Render(kRate / 10, At(0, Note()));
  juce::AudioBuffer<float> audio(plugin->getTotalNumOutputChannels(), 4800);
  juce::MidiBuffer midi;
  plugin->processBlockBypassed(audio, midi);
  std::vector<std::pair<int, int>> sent;
  for (const auto event : midi)
    sent.emplace_back(event.getMessage().getControllerNumber(),
                      event.getMessage().getControllerValue());
  EXPECT_EQ(sent, (std::vector<std::pair<int, int>>{{7, 127}, {8, 95}, {9, 0}}));
}

// Nothing is what a signal says when it moves nothing, and what a host's own bypass leaves.
TEST_F(ModulatorTest, BypassedASignalIsSilentEvenWhereItRestsHigh) {
  Set(id::kEnvelope[0].way, 1.0f);
  ASSERT_EQ(Render(512).getSample(kEnvelope1, 511), 1.0f);
  juce::AudioBuffer<float> audio(plugin->getTotalNumOutputChannels(), 512);
  juce::MidiBuffer midi;
  plugin->processBlockBypassed(audio, midi);
  EXPECT_EQ(audio.getMagnitude(0, 512), 0.0f);
  EXPECT_EQ(Render(512).getSample(kEnvelope1, 0), 1.0f) << "And it is back at once";
}

// As every synth's sound is asked, of all eight.
TEST_F(ModulatorTest, AnySettingsAndShapesStayInRangeOnEveryOutput) {
  juce::Random random(1);
  for (int i = 0; i < 100; ++i) {
    for (auto* parameter : plugin->getParameters())
      parameter->setValueNotifyingHost(
          random.nextInt(3) == 0 ? static_cast<float>(random.nextInt(2)) : random.nextFloat());
    Shape shape;
    for (int points = random.nextInt(60); points > 0; --points)
      shape.Add(random.nextFloat(), random.nextFloat());
    for (int point = 0; point < shape.size(); ++point)
      shape.Bend(point, 2.0f * random.nextFloat() - 1.0f);
    shape.Hold(random.nextInt(shape.size()));
    Draw(static_cast<size_t>(random.nextInt(static_cast<int>(kOutputs))), shape);
    const auto audio = Render(4800, At(random.nextInt(4800), Note(random.nextInt(128))));
    for (int channel = kEnvelope1; channel < audio.getNumChannels(); ++channel) {
      const auto range = audio.findMinMax(channel, 0, 4800);
      ASSERT_TRUE(std::isfinite(range.getStart()) && std::isfinite(range.getEnd())) << i;
      ASSERT_GE(range.getStart(), channel < kLfo1 ? 0.0f : -1.0f) << i << " on " << channel;
      ASSERT_LE(range.getEnd(), 1.0f) << i << " on " << channel;
    }
  }
}

TEST_F(ModulatorTest, AllSoundOffAndResetPutEverythingBackAtRest) {
  Render(kRate / 3, At(0, Note()));
  const auto off = Render(512, At(0, juce::MidiMessage::allSoundOff(1)));
  EXPECT_EQ(off.getMagnitude(kEnvelope1, 0, 512), 0.0f);
  // The LFOs start again too.
  plugin->reset();
  const auto first = Render(512);
  Render(kRate / 3);
  plugin->reset();
  const auto again = Render(512);
  for (int i = 0; i < 512; ++i) ASSERT_EQ(again.getSample(kLfo1, i), first.getSample(kLfo1, i));
}

TEST_F(ModulatorTest, TheTailNeverEnds) { EXPECT_TRUE(std::isinf(plugin->getTailLengthSeconds())); }

TEST_F(ModulatorTest, ADrawnShapeIsWhatACustomEnvelopePlays) {
  Draw(0, Shape({{0.0f, 0.25f}, {1.0f, 0.75f}}));
  Set(id::kEnvelope[0].shape, 1.0f);
  Set(id::kEnvelope[0].length, 1.0f);
  EXPECT_NEAR(Render(512).getSample(kEnvelope1, 511), 0.75f, 1e-4f) << "It rests where it ends";
  const auto audio = Render(kRate, At(0, Note()));
  for (int i : {1, kRate / 4, kRate / 2, kRate - 1})
    EXPECT_NEAR(audio.getSample(kEnvelope1, i), 0.25f + 0.5f * static_cast<float>(i) / kRate,
                0.001f)
        << i;
}

TEST_F(ModulatorTest, ADrawnShapeIsWhatACustomLfoPlays) {
  Draw(kEnvelopes, Shape({{0.0f, 0.0f}, {1.0f, 1.0f}}));
  Set(id::kLfo[0].shape, static_cast<float>(Wave::kCustom));
  Set(id::kLfo[0].rate, 2.0f);
  const auto audio = Render(kRate / 2);
  for (int i : {100, kRate / 8, kRate / 4})
    EXPECT_NEAR(audio.getSample(kLfo1, i), -1.0f + 4.0f * static_cast<float>(i) / kRate, 0.01f)
        << i;
}

TEST_F(ModulatorTest, DrawnShapesComeBackWithTheProject) {
  Draw(0, Shape({{0.0f, 1.0f}, {0.5f, 0.125f, 0.5f}, {1.0f, 0.5f}}, 1));
  Set(id::kEnvelope[0].shape, 1.0f);
  juce::MemoryBlock saved;
  plugin->getStateInformation(saved);
  const auto expected = Render(kRate, At(0, Note()));

  plugin.reset(createPluginFilter());
  plugin->prepareToPlay(kRate, 512);
  plugin->setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
  const auto actual = Render(kRate, At(0, Note()));
  for (int i = 0; i < kRate; ++i)
    ASSERT_EQ(actual.getSample(kEnvelope1, i), expected.getSample(kEnvelope1, i)) << i;
  EXPECT_NEAR(actual.getSample(kEnvelope1, kRate - 1), 0.125f, 1e-4f) << "Holding";
}

// Even one saved before anything was drawn, which plays the shapes everything starts with.
TEST_F(ModulatorTest, APresetOfYoursBringsItsShapesAndABuiltInSoundLeavesThem) {
  const juce::String home = std::getenv("HOME");
  setenv("HOME", std::getenv("TEST_TMPDIR"), 1);
  plugin.reset(createPluginFilter());
  setenv("HOME", home.toRawUTF8(), 1);
  Set(id::kEnvelope[0].shape, 1.0f);
  ASSERT_EQ(presets().SaveAs("Starter"), audio::Presets::Saved::kYes);
  const Shape flat({{0.0f, 1.0f}, {1.0f, 1.0f}});
  Draw(0, flat);
  ASSERT_TRUE(presets().Load({"Starter"}));
  EXPECT_EQ(Read(presets().attachment().data)[0], FreshShapes()[0]);
  EXPECT_FALSE(presets().Changed());
  Draw(0, flat);
  ASSERT_TRUE(presets().Load({presets().factory()[1].name, true}));
  EXPECT_EQ(Read(presets().attachment().data)[0], flat);
}

TEST_F(ModulatorTest, DrawingIsAChangeToTheSound) {
  EXPECT_FALSE(presets().Changed());
  Draw(3, Shape({{0.0f, 1.0f}, {1.0f, 1.0f}}));
  EXPECT_TRUE(presets().Changed());
}

// Those can't carry a shape, so one that needed it would play whatever was drawn last.
TEST_F(ModulatorTest, NoBuiltInSoundPlaysADrawnShape) {
  for (const auto& sound : presets().factory()) {
    ASSERT_TRUE(presets().Load({sound.name, true}));
    for (const auto& ids : id::kEnvelope) EXPECT_EQ(Parameter(ids.shape).getValue(), 0.0f);
    for (const auto& ids : id::kLfo)
      EXPECT_NE(Parameter(ids.shape).getCurrentValueAsText(), "Custom") << sound.name;
  }
}

}  // namespace
}  // namespace multienvelope
