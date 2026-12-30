#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <thread>
#include <vector>

#include "domains/media/apps/magpie/deck.h"
#include "domains/media/apps/magpie/factory_sounds.h"
#include "domains/media/apps/magpie/files.h"
#include "domains/media/apps/magpie/parameters.h"
#include "domains/media/apps/magpie/testing.h"
#include "domains/media/libs/audio/dsp/delay.h"
#include "domains/media/libs/audio/plugin/plugin.h"
#include "domains/media/libs/audio/testing/plugin_test.h"
#include "domains/media/libs/audio/testing/signal.h"

namespace magpie {
namespace {

using audio::testing::Tone;
constexpr int kRate = audio::testing::kRate;

std::vector<float> Sine(float hz, float seconds = 1.0f) {
  std::vector<float> out(static_cast<size_t>(seconds * kRate));
  for (size_t i = 0; i < out.size(); ++i)
    out[i] =
        0.5f * std::sin(juce::MathConstants<float>::twoPi * hz * static_cast<float>(i) / kRate);
  return out;
}

class ProcessorTest : public audio::testing::PluginTest {
 protected:
  static audio::Presets& PresetsOf(juce::AudioProcessor& plugin) {
    return dynamic_cast<audio::Plugin&>(plugin).presets();
  }
  static audio::Attachment File(const juce::String& name, const testing::Bytes& bytes) {
    return {.name = name, .data = juce::Base64::toBase64(bytes.data(), bytes.size())};
  }
  // How loud a tone is in the next half second, after a note is struck.
  static float Heard(juce::AudioProcessor& from, float hz) {
    from.reset();
    juce::AudioBuffer<float> audio(2, kRate / 2);
    auto midi = At(0, Note(60));
    from.processBlock(audio, midi);
    const float* const left = audio.getReadPointer(0);
    return Tone({left, left + kRate / 2}, hz, kRate);
  }
};

TEST_F(ProcessorTest, ParameterIdsAreStable) {
  juce::StringArray ids;
  for (auto* parameter : plugin->getParameters())
    ids.add(dynamic_cast<juce::RangedAudioParameter&>(*parameter).getParameterID());
  EXPECT_EQ(ids.joinIntoString(" "),
            "tune start end loop loop_start filter_type cutoff resonance drive "
            "attack decay sustain release level velocity "
            "echo echo_sync echo_time echo_feedback reverb reverb_size reverb_decay "
            "envelope_tune envelope_cutoff envelope_resonance envelope_level "
            "velocity_tune velocity_cutoff velocity_resonance velocity_level "
            "wheel_tune wheel_cutoff wheel_resonance wheel_level");
}

// Every knob reaches the engine, and only its own part of it.
TEST(ParametersTest, EachParameterChangesThePatch) {
  const juce::ScopedJuceInitialiser_GUI juce;
  juce::AudioProcessorGraph host;
  juce::AudioProcessorValueTreeState state(host, nullptr, "Magpie", CreateParameters());
  const PatchReader reader(state);
  // As exactly as a host can put them back.
  for (auto* parameter : host.getParameters())
    parameter->setValueNotifyingHost(parameter->getValue());
  const Patch initial = reader.Read({});
  for (auto* parameter : host.getParameters()) {
    const float before = parameter->getValue();
    parameter->setValueNotifyingHost(before > 0.5f ? 0.0f : 1.0f);
    EXPECT_NE(reader.Read({}), initial) << parameter->getName(64);
    parameter->setValueNotifyingHost(before);
    EXPECT_EQ(reader.Read({}), initial) << parameter->getName(64);
  }
}

TEST_F(ProcessorTest, AnEchoInSyncKeepsToTheSong) {
  auto& sync = dynamic_cast<juce::AudioParameterChoice&>(Parameter("echo_sync"));
  sync = sync.choices.indexOf("1/8");
  Parameter("echo").setValueNotifyingHost(1.0f);
  Parameter("decay").setValueNotifyingHost(0.0f);
  Parameter("sustain").setValueNotifyingHost(0.0f);
  audio::testing::PlayHead host;
  plugin->setPlayHead(&host);
  for (const auto& [bpm, apart] : {std::pair{120.0, 12000}, {150.0, 9600}}) {
    host.Play(bpm, 0.0);
    plugin->reset();
    const auto audio = Render(2 * apart, At(0, Note()));
    EXPECT_LT(audio.getMagnitude(apart - 1000, 1000), 0.01f) << bpm;
    EXPECT_GT(audio.getMagnitude(apart, 1000), 0.05f) << bpm;
  }
}

// Projects store the place in the list.
TEST_F(ProcessorTest, SyncKeepsItsOrder) {
  const auto& sync = dynamic_cast<juce::AudioParameterChoice&>(Parameter("echo_sync"));
  EXPECT_EQ(sync.choices.joinIntoString(", ").toStdString(),
            "Off, 1 bar, 1/2 dotted, 1/2, 1/2 triplet, 1/4 dotted, 1/4, 1/4 triplet, 1/8 dotted, "
            "1/8, 1/8 triplet, 1/16 dotted, 1/16, 1/16 triplet, 1/32 dotted, 1/32, 1/32 triplet");
}

TEST_F(ProcessorTest, WithSyncTheTailHasRoomForAnyTempo) {
  Parameter("echo").setValueNotifyingHost(1.0f);
  const double free = plugin->getTailLengthSeconds();
  auto& sync = dynamic_cast<juce::AudioParameterChoice&>(Parameter("echo_sync"));
  sync = sync.choices.indexOf("1/16");
  EXPECT_GT(plugin->getTailLengthSeconds(), std::max(free, double{audio::Delay::kLongest}));
}

// Or an export would cut it off.
TEST_F(ProcessorTest, AShorterEchoTimeLeavesTheHostRoomForTheEchoOnItsWay) {
  const auto set = [&](const char* id, float value) {
    auto& parameter = dynamic_cast<juce::RangedAudioParameter&>(Parameter(id));
    parameter.setValueNotifyingHost(parameter.convertTo0to1(value));
  };
  set("echo", 1.0f);
  set("echo_time", 2.0f);
  set("echo_feedback", 0.0f);
  set("release", 0.005f);
  Render(kRate / 10, At(0, Note()));
  Render(kRate / 10, At(0, juce::MidiMessage::noteOff(1, 60)));
  set("echo_time", 0.01f);
  const auto tail = static_cast<int>(plugin->getTailLengthSeconds() * kRate);
  const auto out = Render(tail + 3 * kRate);
  EXPECT_GT(out.getMagnitude(0, tail), 0.1f);
  EXPECT_LT(out.getMagnitude(tail, 3 * kRate), 1e-3f);
  EXPECT_LT(plugin->getTailLengthSeconds(), 0.1) << "Once it is out, the tail is short again";
}

TEST_F(ProcessorTest, AQuietRecordingPlaysAsLoudAsAnother) {
  auto quiet = Sine(700.0f);
  for (float& sample : quiet) sample /= 30.0f;
  PresetsOf(*plugin).Attach(File("a.wav", testing::Wav(Sine(700.0f))));
  const float loud = Heard(*plugin, 700.0f);
  PresetsOf(*plugin).Attach(File("b.wav", testing::Wav(quiet)));
  EXPECT_NEAR(Heard(*plugin, 700.0f), loud, 0.02f * loud);
}

TEST_F(ProcessorTest, ARecordingPlaysFromTheNextNote) {
  EXPECT_LT(Heard(*plugin, 700.0f), 0.01f);
  PresetsOf(*plugin).Attach(File("a.wav", testing::Wav(Sine(700.0f))));
  EXPECT_GT(Heard(*plugin, 700.0f), 0.1f);
  PresetsOf(*plugin).Attach({});
  EXPECT_LT(Heard(*plugin, 700.0f), 0.01f);
  EXPECT_GT(Heard(*plugin, 261.63f), 0.05f);
}

// Wherever the project is opened, and whatever has become of the file.
TEST_F(ProcessorTest, AProjectHasTheRecordingInIt) {
  PresetsOf(*plugin).Attach(File("a.aif", testing::Aiff(Sine(700.0f))));
  juce::MemoryBlock saved;
  plugin->getStateInformation(saved);
  const std::unique_ptr<juce::AudioProcessor> other(createPluginFilter());
  other->prepareToPlay(kRate, 512);
  other->setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
  EXPECT_GT(Heard(*other, 700.0f), 0.1f);
}

TEST_F(ProcessorTest, TheBuiltInSoundsKeepTheRecording) {
  PresetsOf(*plugin).Attach(File("a.wav", testing::Wav(Sine(700.0f))));
  for (const char* id : {"start", "end", "loop_start"}) Parameter(id).setValueNotifyingHost(0.4f);
  Parameter("end").setValueNotifyingHost(0.9f);
  Parameter("cutoff").setValueNotifyingHost(0.9f);
  ASSERT_TRUE(PresetsOf(*plugin).Load({"Init", true}));
  EXPECT_GT(Heard(*plugin, 700.0f), 0.05f);
  // And how it is trimmed, but nothing else.
  for (const char* id : {"start", "loop_start"})
    EXPECT_NEAR(Parameter(id).getValue(), 0.4f, 1e-4f) << id;
  EXPECT_NEAR(Parameter("end").getValue(), 0.9f, 1e-4f);
  EXPECT_EQ(Parameter("cutoff").getValue(), Parameter("cutoff").getDefaultValue());
}

// Another version may read what this one can't, so it stays in the project.
TEST_F(ProcessorTest, WhatCannotBePlayedIsSilentAndKept) {
  const audio::Attachment odd = File("a.wav", testing::Bytes(500, 'x'));
  PresetsOf(*plugin).Attach(odd);
  EXPECT_EQ(Render(4800, At(0, Note())).getMagnitude(0, 4800), 0.0f);
  EXPECT_EQ(PresetsOf(*plugin).attachment(), odd);
  PresetsOf(*plugin).Attach({.name = "b.wav", .data = "not base64!"});
  EXPECT_EQ(Render(4800, At(0, Note())).getMagnitude(0, 4800), 0.0f);
}

// For the sanitizers to watch.
TEST_F(ProcessorTest, RecordingsCanChangeWhileItPlays) {
  std::atomic<bool> done{false};
  std::thread audio([&] {
    for (int i = 0; !done; ++i)
      Render(64, i % 50 == 0 ? At(0, Note(48 + i % 24)) : juce::MidiBuffer());
  });
  for (int i = 0; i < 100; ++i)
    PresetsOf(*plugin).Attach(
        File("a.wav", testing::Wav(Sine(300.0f + static_cast<float>(i), 0.02f))));
  done = true;
  audio.join();
  plugin->reset();
  Render(64, At(0, Note()));
}

class DeckTest : public ProcessorTest {
 protected:
  ~DeckTest() override { folder.deleteRecursively(); }

  juce::File Write(const juce::String& name, const testing::Bytes& bytes) const {
    const auto file = folder.getChildFile(name);
    file.create();
    EXPECT_TRUE(file.replaceWithData(bytes.data(), bytes.size()));
    return file;
  }

  const juce::File folder =
      juce::File(::testing::TempDir()).getNonexistentChildFile("magpie", "", false);
  audio::Presets& presets = PresetsOf(*plugin);
  Deck deck{presets};
};

TEST_F(DeckTest, OpensAFileAndForgetsIt) {
  EXPECT_EQ(deck.loaded().name, "");
  const size_t shiny = deck.Take().size();
  EXPECT_EQ(deck.Load(Write("caw.wav", testing::Wav(Sine(700.0f)))), "");
  EXPECT_EQ(deck.loaded().name, "caw.wav");
  EXPECT_EQ(deck.loaded().problem, "");
  EXPECT_EQ(deck.Take().size(), size_t{kRate});
  deck.Eject();
  EXPECT_EQ(deck.loaded().name, "");
  EXPECT_EQ(deck.Take().size(), shiny);
}

TEST_F(DeckTest, AFileItCannotPlayLeavesTheLast) {
  ASSERT_EQ(deck.Load(Write("caw.wav", testing::Wav(Sine(700.0f)))), "");
  EXPECT_EQ(deck.Load(Write("words.wav", testing::Bytes(100, 'x'))),
            "That isn't a WAV or AIFF file");
  EXPECT_EQ(deck.Load(Write("long.wav", testing::Bytes(kLargestFile + 1))),
            "That file is over 32 MB");
  EXPECT_EQ(deck.Load(folder.getChildFile("gone.wav")), "That file can't be opened");
  EXPECT_EQ(deck.loaded().name, "caw.wav");
}

class SoundsTest : public ProcessorTest {
 protected:
  void ForEach(auto&& visit) {
    for (const auto& preset : PresetsOf(*plugin).All()) {
      ASSERT_TRUE(PresetsOf(*plugin).Load(preset));
      plugin->reset();
      visit(preset.name);
    }
  }
};

TEST_F(SoundsTest, EachSetsOnlyRealParametersWithinTheirRange) {
  for (const auto& sound : FactorySounds()) {
    for (const auto& [id, value] : sound.settings) {
      const auto& range = Parameter(id).getNormalisableRange();
      EXPECT_GE(value, range.start) << sound.name << " " << id;
      EXPECT_LE(value, range.end) << sound.name << " " << id;
    }
  }
}

TEST_F(SoundsTest, EachPlaysAChordAtASensibleLevel) {
  ForEach([&](const juce::String& name) {
    juce::MidiBuffer chord;
    for (int note : {48, 55, 64, 71})
      chord.addEvent(juce::MidiMessage::noteOn(1, note, juce::uint8{100}), 0);
    const auto audio = Render(2 * kRate, chord);
    EXPECT_GT(audio.getMagnitude(0, 2 * kRate), 0.15f) << name;
    EXPECT_LT(audio.getMagnitude(0, 2 * kRate), 0.95f) << name;
  });
}

}  // namespace
}  // namespace magpie
