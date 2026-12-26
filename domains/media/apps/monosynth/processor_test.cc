#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <memory>
#include <stdexcept>
#include <string>

#include "domains/media/apps/monosynth/parameters.h"

namespace monosynth {
namespace {

constexpr int kRate = 48000;

// Drives the plug-in the way a host does: only through AudioProcessor.
class ProcessorTest : public ::testing::Test {
 protected:
  ProcessorTest() { plugin->prepareToPlay(kRate, 512); }

  juce::RangedAudioParameter& Parameter(const juce::String& id) { return Parameter(*plugin, id); }

  static juce::RangedAudioParameter& Parameter(juce::AudioProcessor& from, const juce::String& id) {
    for (auto* parameter : from.getParameters()) {
      auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(parameter);
      if (ranged != nullptr && ranged->getParameterID() == id) return *ranged;
    }
    throw std::runtime_error("no parameter " + id.toStdString());
  }

  juce::AudioBuffer<float> Render(int samples, juce::MidiBuffer midi = {}) {
    juce::AudioBuffer<float> audio(plugin->getTotalNumOutputChannels(), samples);
    // Hosts reuse buffers, so an instrument has to overwrite what it is given.
    for (int c = 0; c < audio.getNumChannels(); ++c)
      juce::FloatVectorOperations::fill(audio.getWritePointer(c), 9.0f, samples);
    plugin->processBlock(audio, midi);
    return audio;
  }

  static juce::MidiBuffer At(int sample, const juce::MidiMessage& message) {
    juce::MidiBuffer midi;
    midi.addEvent(message, sample);
    return midi;
  }

  static juce::MidiMessage Note(int note = 60) {
    return juce::MidiMessage::noteOn(1, note, juce::uint8{127});
  }

  juce::ScopedJuceInitialiser_GUI juce_;
  std::unique_ptr<juce::AudioProcessor> plugin{createPluginFilter()};
};

TEST_F(ProcessorTest, IsAnInstrument) {
  EXPECT_EQ(plugin->getName(), "Monosynth");
  EXPECT_TRUE(plugin->acceptsMidi());
  EXPECT_EQ(plugin->getTotalNumInputChannels(), 0);
  EXPECT_EQ(plugin->getTotalNumOutputChannels(), 2);
  EXPECT_EQ(Render(512).getMagnitude(0, 512), 0.0f);
}

TEST_F(ProcessorTest, NotesStartOnTheirSample) {
  const auto audio = Render(512, At(300, Note()));
  EXPECT_EQ(audio.getMagnitude(0, 300), 0.0f);
  EXPECT_GT(audio.getMagnitude(300, 212), 0.01f);
}

TEST_F(ProcessorTest, BlockSizeDoesNotChangeTheSound) {
  const auto whole = Render(512, At(100, Note()));
  plugin->reset();
  Render(100);
  const auto first = Render(1, At(0, Note()));
  const auto rest = Render(411);
  EXPECT_EQ(whole.getSample(0, 100), first.getSample(0, 0));
  for (int i = 0; i < 411; ++i) ASSERT_EQ(whole.getSample(0, 101 + i), rest.getSample(0, i)) << i;
}

TEST_F(ProcessorTest, MonoAndStereoCarryTheSameSignal) {
  const auto stereo = Render(512, At(0, Note()));
  for (int i = 0; i < 512; ++i) ASSERT_EQ(stereo.getSample(0, i), stereo.getSample(1, i));

  juce::AudioProcessor::BusesLayout mono;
  mono.outputBuses.add(juce::AudioChannelSet::mono());
  ASSERT_TRUE(plugin->setBusesLayout(mono));
  plugin->prepareToPlay(kRate, 512);
  EXPECT_GT(Render(512, At(0, Note())).getMagnitude(0, 512), 0.01f);

  juce::AudioProcessor::BusesLayout surround;
  surround.outputBuses.add(juce::AudioChannelSet::create5point1());
  EXPECT_FALSE(plugin->checkBusesLayoutSupported(surround));
}

TEST_F(ProcessorTest, NoteOffAndAllNotesOffRelease) {
  for (const auto& off : {juce::MidiMessage::noteOff(1, 60), juce::MidiMessage::allNotesOff(1),
                          juce::MidiMessage::noteOn(1, 60, juce::uint8{0})}) {
    Render(512, At(0, Note()));
    EXPECT_GT(Render(512, At(0, off)).getMagnitude(0, 512), 0.01f);
    Render(kRate);
    EXPECT_EQ(Render(512).getMagnitude(0, 512), 0.0f);
  }
}

TEST_F(ProcessorTest, AllSoundOffAndResetSilence) {
  Render(512, At(0, Note()));
  EXPECT_EQ(Render(512, At(0, juce::MidiMessage::allSoundOff(1))).getMagnitude(0, 512), 0.0f);
  Render(512, At(0, Note()));
  EXPECT_GT(Render(512).getMagnitude(0, 512), 0.01f);
  plugin->reset();
  EXPECT_EQ(Render(512).getMagnitude(0, 512), 0.0f);
}

// JUCE's wrappers add the bypass and call this in place of processBlock.
TEST_F(ProcessorTest, ANoteReleasedWhileBypassedDoesNotHang) {
  const auto bypassed = [&](juce::MidiBuffer midi) {
    juce::AudioBuffer<float> audio(2, kRate);
    plugin->processBlockBypassed(audio, midi);
    return audio.getMagnitude(0, kRate);
  };
  Render(512, At(0, Note()));
  EXPECT_EQ(bypassed({}), 0.0f);
  EXPECT_GT(Render(512).getMagnitude(0, 512), 0.01f);  // Still held, so still there.
  EXPECT_EQ(bypassed(At(0, juce::MidiMessage::noteOff(1, 60))), 0.0f);
  EXPECT_EQ(Render(512).getMagnitude(0, 512), 0.0f);
}

TEST_F(ProcessorTest, PitchWheelBendsTwoSemitones) {
  const auto cycles = [&](int wheel) {
    Parameter("cutoff").setValueNotifyingHost(1.0f);
    plugin->reset();
    auto midi = At(0, juce::MidiMessage::pitchWheel(1, wheel));
    midi.addEvent(Note(69), 0);
    const auto audio = Render(kRate, midi);
    int count = 0;
    for (int i = 1; i < kRate; ++i)
      count += audio.getSample(0, i - 1) < 0 && audio.getSample(0, i) >= 0;
    return count;
  };
  EXPECT_NEAR(cycles(8192), 440, 1);
  EXPECT_NEAR(cycles(0), 392, 1);
  EXPECT_NEAR(cycles(16383), 494, 1);
}

TEST_F(ProcessorTest, TheLevelControlTurnsItOff) {
  Parameter("level").setValueNotifyingHost(0.0f);
  EXPECT_EQ(Render(4800, At(0, Note())).getMagnitude(0, 4800), 0.0f);
}

// Sessions and automation are stored against these, so a change here breaks
// saved work.
TEST_F(ProcessorTest, ParameterIdsAreStable) {
  juce::StringArray ids;
  for (auto* parameter : plugin->getParameters())
    ids.add(dynamic_cast<juce::RangedAudioParameter&>(*parameter).getParameterID());
  EXPECT_EQ(ids.joinIntoString(" "),
            "wave glide cutoff resonance sweep attack decay sustain release level");
}

TEST_F(ProcessorTest, StateComesBackInAFreshInstance) {
  float value = 0.05f;
  for (auto* parameter : plugin->getParameters()) parameter->setValueNotifyingHost(value += 0.08f);
  juce::MemoryBlock saved;
  plugin->getStateInformation(saved);

  const std::unique_ptr<juce::AudioProcessor> other(createPluginFilter());
  other->setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
  for (int i = 0; i < plugin->getParameters().size(); ++i)
    EXPECT_NEAR(other->getParameters()[i]->getValue(), plugin->getParameters()[i]->getValue(),
                1e-4f)
        << i;
}

TEST_F(ProcessorTest, BrokenStateIsIgnored) {
  auto& cutoff = Parameter("cutoff");
  cutoff.setValueNotifyingHost(0.25f);
  plugin->setStateInformation(nullptr, 0);
  plugin->setStateInformation("not a preset", 12);
  juce::MemoryBlock foreign;
  juce::AudioProcessor::copyXmlToBinary(juce::XmlElement("SomeOtherPlugin"), foreign);
  plugin->setStateInformation(foreign.getData(), static_cast<int>(foreign.getSize()));
  EXPECT_NEAR(cutoff.getValue(), 0.25f, 1e-4f);
}

TEST_F(ProcessorTest, NonFiniteStateValuesAreIgnored) {
  juce::MemoryBlock saved;
  plugin->getStateInformation(saved);
  const auto xml =
      juce::AudioProcessor::getXmlFromBinary(saved.getData(), static_cast<int>(saved.getSize()));
  ASSERT_NE(xml, nullptr);
  int values = 0;
  for (auto* parameter : xml->getChildIterator()) {
    ASSERT_TRUE(parameter->hasAttribute("value"));
    parameter->setAttribute("value", ++values % 2 == 0 ? "nan" : "inf");
  }
  EXPECT_EQ(values, plugin->getParameters().size());
  juce::AudioProcessor::copyXmlToBinary(*xml, saved);
  plugin->setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
  for (auto* parameter : plugin->getParameters())
    EXPECT_TRUE(std::isfinite(parameter->getValue())) << parameter->getName(32);
}

TEST_F(ProcessorTest, EveryControlReachesItsOwnSetting) {
  juce::AudioProcessorGraph host;
  juce::AudioProcessorValueTreeState state(host, nullptr, "test", CreateParameters());
  const auto set = [&](const char* id, float value) {
    auto& parameter = *state.getParameter(id);
    parameter.setValueNotifyingHost(parameter.convertTo0to1(value));
  };
  set(id::kWave, 2);
  set(id::kGlide, 0.1f);
  set(id::kCutoff, 300);
  set(id::kResonance, 0.2f);
  set(id::kSweep, 3);
  set(id::kAttack, 0.4f);
  set(id::kDecay, 0.5f);
  set(id::kSustain, 0.6f);
  set(id::kRelease, 0.7f);
  set(id::kLevel, -20);
  const Patch patch = ReadPatch(state);
  EXPECT_EQ(patch.wave, Wave::kTriangle);
  EXPECT_NEAR(patch.glide_s, 0.1f, 1e-3f);
  EXPECT_NEAR(patch.cutoff_hz, 300, 0.1f);
  EXPECT_NEAR(patch.resonance, 0.2f, 1e-3f);
  EXPECT_NEAR(patch.sweep_octaves, 3, 1e-3f);
  EXPECT_NEAR(patch.attack_s, 0.4f, 1e-3f);
  EXPECT_NEAR(patch.decay_s, 0.5f, 1e-3f);
  EXPECT_NEAR(patch.sustain, 0.6f, 1e-3f);
  EXPECT_NEAR(patch.release_s, 0.7f, 1e-3f);
  EXPECT_NEAR(patch.level, 0.1f, 1e-3f);
}

TEST_F(ProcessorTest, ValuesReadInTheirUnits) {
  const auto reads = [&](const char* id, float value) {
    auto& parameter = Parameter(id);
    return parameter.getText(parameter.convertTo0to1(value), 0).toStdString();
  };
  EXPECT_EQ(reads("wave", 1), "Square");
  EXPECT_EQ(reads("attack", 0.24f), "240 ms");
  EXPECT_EQ(reads("attack", 0.9999f), "1.00 s");
  EXPECT_EQ(reads("cutoff", 440), "440 Hz");
  EXPECT_EQ(reads("cutoff", 1200), "1.20 kHz");
  EXPECT_EQ(reads("sustain", 0.6f), "60%");
  EXPECT_EQ(reads("sweep", 2), "2.0 oct");
  EXPECT_EQ(reads("level", -6), "-6.0 dB");
  EXPECT_EQ(reads("level", -60), "Off");
}

TEST_F(ProcessorTest, WhatAValueReadsAsCanBeTypedBackIn) {
  for (auto* parameter : plugin->getParameters()) {
    for (float value : {0.0f, 0.2f, 0.5f, 0.8f, 1.0f}) {
      const auto text = parameter->getText(value, 0);
      EXPECT_EQ(parameter->getText(parameter->getValueForText(text), 0), text);
    }
  }
}

}  // namespace
}  // namespace monosynth
