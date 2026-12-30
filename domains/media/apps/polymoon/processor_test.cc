#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

#include "domains/media/apps/polymoon/chances.h"
#include "domains/media/apps/polymoon/factory_sounds.h"
#include "domains/media/apps/polymoon/parameters.h"
#include "domains/media/libs/audio/dsp/filter.h"
#include "domains/media/libs/audio/presets/presets.h"
#include "domains/media/libs/audio/testing/plugin_test.h"

namespace polymoon {
namespace {

using audio::kNoteLengths;
using ProcessorTest = audio::testing::PluginTest;
constexpr int kRate = audio::testing::kRate;

juce::MidiBuffer Chord() {
  juce::MidiBuffer midi;
  for (int note : {48, 55, 64, 71})
    midi.addEvent(juce::MidiMessage::noteOn(1, note, juce::uint8{100}), 0);
  return midi;
}

// Every knob reaches the engine, and only its own part of it.
TEST(ParametersTest, EachParameterChangesThePatch) {
  const juce::ScopedJuceInitialiser_GUI juce;
  juce::AudioProcessorGraph host;
  juce::AudioProcessorValueTreeState state(host, nullptr, "Polymoon", CreateParameters());
  const PatchReader reader(state);
  const Patch initial = reader.Read();
  for (auto* parameter : host.getParameters()) {
    // The effects have a part of their own: see FxTest.
    const auto id = dynamic_cast<juce::RangedAudioParameter&>(*parameter).getParameterID();
    if (id.startsWith("delay_") || id.startsWith("reverb_")) continue;
    const float before = parameter->getValue();
    parameter->setValueNotifyingHost(before > 0.5f ? 0.0f : 1.0f);
    EXPECT_NE(reader.Read(), initial) << parameter->getName(64);
    parameter->setValueNotifyingHost(before);
    EXPECT_EQ(reader.Read(), initial) << parameter->getName(64);
  }
}

TEST(ParametersTest, EveryFilterIsTheOneItIsCalled) {
  const juce::ScopedJuceInitialiser_GUI juce;
  juce::AudioProcessorGraph host;
  juce::AudioProcessorValueTreeState state(host, nullptr, "Polymoon", CreateParameters());
  const PatchReader reader(state);
  const auto set = [&](const char* id, const char* name) {
    auto& parameter = *state.getParameter(id);
    parameter.setValueNotifyingHost(parameter.getValueForText(name));
    EXPECT_EQ(parameter.getCurrentValueAsText(), name);
    return reader.Read();
  };
  using enum FilterType;
  for (const auto& [name, type] : {std::pair{"High-pass", kHighPass},
                                   {"Band-pass", kBandPass},
                                   {"Notch", kNotch},
                                   {"Low-pass", kLowPass}})
    EXPECT_EQ(set(id::kFilterType, name).filter_type, type) << name;
  using enum FilterSlope;
  for (const auto& [name, slope] :
       {std::pair{"24 dB/oct", k24}, {"48 dB/oct", k48}, {"12 dB/oct", k12}})
    EXPECT_EQ(set(id::kFilterSlope, name).filter_slope, slope) << name;
  EXPECT_TRUE(set(id::kRetrigger, "On").retrigger);
  EXPECT_FALSE(set(id::kRetrigger, "Off").retrigger);
}

// Sessions and automation are stored against these, so a change here breaks
// saved work.
TEST_F(ProcessorTest, ParameterIdsAreStable) {
  juce::StringArray ids;
  for (auto* parameter : plugin->getParameters())
    ids.add(dynamic_cast<juce::RangedAudioParameter&>(*parameter).getParameterID());
  EXPECT_EQ(
      ids.joinIntoString(" "),
      "wave level_1 wave_2 interval level_2 noise_level tune unison detune width glide "
      "filter_type filter_slope cutoff resonance filter_key_track filter_drive rate shape sync "
      "level spread stereo velocity retrigger "
      "attack decay sustain release attack_2 decay_2 sustain_2 release_2 "
      "lfo_tune lfo_width lfo_level_1 lfo_interval lfo_level_2 lfo_cutoff lfo_resonance "
      "lfo_level lfo_spread lfo_stereo lfo_noise_level "
      "envelope_tune envelope_width envelope_level_1 envelope_interval envelope_level_2 "
      "envelope_cutoff envelope_resonance envelope_level envelope_spread envelope_stereo "
      "envelope_noise_level "
      "envelope_2_tune envelope_2_width envelope_2_level_1 envelope_2_interval "
      "envelope_2_level_2 envelope_2_cutoff envelope_2_resonance envelope_2_level "
      "envelope_2_spread envelope_2_stereo envelope_2_noise_level "
      "velocity_tune velocity_width velocity_level_1 velocity_interval velocity_level_2 "
      "velocity_cutoff velocity_resonance velocity_level velocity_spread velocity_stereo "
      "velocity_noise_level "
      "wheel_tune wheel_width wheel_level_1 wheel_interval wheel_level_2 "
      "wheel_cutoff wheel_resonance wheel_level wheel_spread wheel_stereo wheel_noise_level "
      "delay_on delay_sync delay_time delay_feedback delay_ping_pong delay_mix "
      "reverb_on reverb_size reverb_decay reverb_damping reverb_mix");
}

// An Audio Unit numbers its parameters in the order of their versions, so one
// added later needs a later version to leave the others' automation alone.
TEST_F(ProcessorTest, LaterParametersHaveLaterVersions) {
  for (auto* parameter : plugin->getParameters()) {
    const auto id = dynamic_cast<juce::RangedAudioParameter&>(*parameter).getParameterID();
    const bool played = id.startsWith("velocity_") || id.startsWith("wheel_");
    const bool effect = id.startsWith("delay_") || id.startsWith("reverb_");
    const int version = effect                             ? 8
                        : played                           ? 7
                        : id.contains("noise")             ? 6
                        : id == "retrigger"                ? 5
                        : id == "unison" || id == "detune" ? 4
                        : id == "sync"                     ? 3
                        : id.contains("stereo")            ? 2
                                                           : 1;
    EXPECT_EQ(parameter->getVersionHint(), version) << id;
  }
}

TEST_F(ProcessorTest, AnOlderSessionOpensAsItSounded) {
  juce::MemoryBlock saved;
  plugin->getStateInformation(saved);
  const auto xml =
      juce::AudioProcessor::getXmlFromBinary(saved.getData(), static_cast<int>(saved.getSize()));
  const std::vector<const char*> kNoise{"noise_level", "lfo_noise_level", "envelope_noise_level",
                                        "envelope_2_noise_level"};
  const std::vector<const char*> kPlayed{"velocity_cutoff", "wheel_cutoff"};
  auto added = kNoise;
  added.insert(added.end(), kPlayed.begin(), kPlayed.end());
  for (const char* id : added) {
    xml->removeChildElement(xml->getChildByAttribute("id", id), true);
    Parameter(id).setValueNotifyingHost(1.0f);
  }
  for (const char* id : {"unison", "retrigger"}) {
    auto* const later = xml->getChildByAttribute("id", id);
    ASSERT_NE(later, nullptr) << id;
    xml->removeChildElement(later, true);
    Parameter(id).setValueNotifyingHost(1.0f);
    EXPECT_NE(Parameter(id).getCurrentValueAsText(), "Off") << id;
  }
  juce::AudioProcessor::copyXmlToBinary(*xml, saved);
  plugin->setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
  for (const char* id : {"unison", "retrigger"})
    EXPECT_EQ(Parameter(id).getCurrentValueAsText(), "Off") << id;
  for (const char* id : kNoise) EXPECT_EQ(Parameter(id).getCurrentValueAsText(), "0%") << id;
  for (const char* id : kPlayed) EXPECT_EQ(Parameter(id).getCurrentValueAsText(), "0.00 oct") << id;
}

TEST_F(ProcessorTest, WithRetriggerAKeyStruckAgainSoundsTheSame) {
  const auto twice = [&](bool on) {
    Parameter("retrigger").setValueNotifyingHost(on ? 1.0f : 0.0f);
    plugin->reset();
    const auto first = Render(2400, At(0, Note(45)));
    Render(480, At(0, juce::MidiMessage::noteOff(1, 45)));
    const auto again = Render(2400, At(0, Note(45)));
    float apart = 0.0f;
    for (int i = 100; i < 2400; ++i)  // Once the last has gone.
      apart = std::max(apart, std::abs(again.getSample(0, i) - first.getSample(0, i)));
    return apart;
  };
  EXPECT_LT(twice(true), 1e-4f);
  EXPECT_GT(twice(false), 0.02f);
}

// So a session or a sound from before them is as it was.
TEST_F(ProcessorTest, VelocityAndTheWheelMoveNothingUntilRouted) {
  for (const Source& source : {kVelocity, kWheel})
    for (const Route& route : kRoutes)
      EXPECT_EQ(Parameter(route.ids[source.index]).getDefaultValue(), 0.5f) << route.id;
}

TEST(ChancesTest, TheDiceLeaveVelocityAndTheWheelAlone) {
  const auto kept = NewSounds().kept;
  for (const Source& source : {kVelocity, kWheel})
    for (const Route& route : kRoutes)
      EXPECT_EQ(std::ranges::count(kept, route.ids[source.index]), 1) << route.name;
}

TEST_F(ProcessorTest, TheModWheelMovesWhatItIsRoutedTo) {
  Parameter("wheel_level").setValueNotifyingHost(0.0f);  // All the way down.
  const auto turn = [](int to) { return At(0, juce::MidiMessage::controllerEvent(1, 1, to)); };
  Render(4800, Chord());
  EXPECT_GT(Render(4800).getMagnitude(0, 4800), 0.05f);
  Render(4800, turn(127));
  EXPECT_LT(Render(4800).getMagnitude(0, 4800), 0.001f);
  Render(4800, turn(0));
  EXPECT_GT(Render(4800).getMagnitude(0, 4800), 0.05f);
}

TEST_F(ProcessorTest, AChordIsWideAndMonoStillHasAllOfIt) {
  const auto stereo = Render(kRate, Chord());
  float apart = 0.0f;
  for (int i = 0; i < stereo.getNumSamples(); ++i)
    apart = std::max(apart, std::abs(stereo.getSample(0, i) - stereo.getSample(1, i)));
  EXPECT_GT(apart, 0.05f);

  juce::AudioProcessor::BusesLayout mono;
  mono.outputBuses.add(juce::AudioChannelSet::mono());
  ASSERT_TRUE(plugin->setBusesLayout(mono));
  plugin->prepareToPlay(kRate, 512);
  juce::AudioBuffer<float> one(1, kRate);
  auto midi = Chord();
  plugin->processBlock(one, midi);
  EXPECT_GT(one.getRMSLevel(0, 0, kRate),
            0.8f * std::min(stereo.getRMSLevel(0, 0, kRate), stereo.getRMSLevel(1, 0, kRate)));
}

class SoundsTest : public ProcessorTest {
 protected:
  void LoadSound(const juce::String& name) {
    for (const auto& preset : presets.All()) {
      if (preset.name != name) continue;
      ASSERT_TRUE(presets.Load(preset));
      juce::MemoryBlock session;
      juce::AudioProcessor::copyXmlToBinary(*presets.Session(), session);
      plugin->setStateInformation(session.getData(), static_cast<int>(session.getSize()));
      plugin->reset();
      return;
    }
    FAIL() << name;
  }

  juce::AudioProcessorGraph host;
  juce::AudioProcessorValueTreeState state{host, nullptr, "Polymoon", CreateParameters()};
  audio::Presets presets{state, FactorySounds(), juce::File("/nonexistent")};
};

TEST_F(SoundsTest, EachSetsOnlyRealParametersWithinTheirRange) {
  for (const auto& sound : FactorySounds()) {
    for (const auto& [id, value] : sound.settings) {
      const auto* parameter = state.getParameter(id);
      ASSERT_NE(parameter, nullptr) << sound.name << " " << id;
      const auto& range = parameter->getNormalisableRange();
      EXPECT_GE(value, range.start) << sound.name << " " << id;
      EXPECT_LE(value, range.end) << sound.name << " " << id;
    }
  }
}

// Where one keeps to the song, its own rate is right for 174 BPM, to go back to.
TEST_F(SoundsTest, AWobbleKeepsToTheSong) {
  juce::StringArray synced;
  for (const auto& sound : FactorySounds()) {
    LoadSound(sound.name);
    const Patch patch = PatchReader(state).Read();
    if (patch.lfo_sync == 0) continue;
    synced.add(sound.name);
    const double quarters = kNoteLengths[static_cast<size_t>(patch.lfo_sync)].In({});
    EXPECT_NEAR(174.0 / 60.0 / quarters, static_cast<double>(patch.lfo_hz), 0.01) << sound.name;
  }
  EXPECT_EQ(synced.joinIntoString(", "), "Neuro Bass, Growl Bass, Neuro Lead");
}

// Loud enough to hear and quiet enough to play a chord on, whichever you step to.
TEST_F(SoundsTest, EachPlaysAChordAtASensibleLevel) {
  ASSERT_GE(FactorySounds().size(), 10u);
  for (const auto& sound : FactorySounds()) {
    LoadSound(sound.name);
    const auto audio = Render(2 * kRate, Chord());
    for (int side : {0, 1}) {
      const float peak = audio.getMagnitude(side, 0, audio.getNumSamples());
      EXPECT_GT(peak, 0.15f) << sound.name << side;
      EXPECT_LT(peak, 0.9f) << sound.name << side;
    }
  }
}

// A run of them on one key has the same attack each time.
TEST_F(SoundsTest, OnlyAPluckRetriggers) {
  for (const auto& sound : FactorySounds()) {
    LoadSound(sound.name);
    EXPECT_EQ(PatchReader(state).Read().retrigger, juce::String(sound.name).contains("Pluck"))
        << sound.name;
  }
}

// Quick to speak, and gone by itself while the key is still down.
TEST_F(SoundsTest, APluckDiesAwayUnderAHeldKey) {
  int plucks = 0;
  for (const auto& sound : FactorySounds()) {
    if (!juce::String(sound.name).contains("Pluck")) continue;
    ++plucks;
    LoadSound(sound.name);
    const auto audio = Render(3 * kRate, Chord());
    const auto peak = [&](int from, int samples) { return audio.getMagnitude(from, samples); };
    EXPECT_GT(peak(0, kRate / 20), 0.7f * peak(0, 3 * kRate)) << sound.name;
    EXPECT_LT(peak(2 * kRate, kRate), 0.1f * peak(0, kRate)) << sound.name;
  }
  EXPECT_GE(plucks, 5);
}

TEST_F(SoundsTest, TheWheelOpensEverySoundItIsRoutedIn) {
  int found = 0;
  for (const auto& sound : FactorySounds()) {
    const juce::String name(sound.name);
    LoadSound(sound.name);
    if (Parameter("wheel_cutoff").getCurrentValueAsText() == "0.00 oct") continue;
    ++found;
    const auto down = Strike(45, 100, 0), up = Strike(45, 100, 127);
    EXPECT_GT(up.brightness, 1.1f * down.brightness) << name;
    EXPECT_LT(Strike(45, 127, 127).peak, 0.95f) << name;
  }
  EXPECT_GE(found, 8);
}

TEST_F(SoundsTest, AChordHasRoomWithTheWheelUp) {
  for (const auto& sound : FactorySounds()) {
    LoadSound(sound.name);
    Render(512, At(0, juce::MidiMessage::controllerEvent(1, 1, 127)));
    EXPECT_LT(Render(2 * kRate, Chord()).getMagnitude(0, 2 * kRate), 0.95f) << sound.name;
  }
}

// Brighter, and not only louder.
TEST_F(SoundsTest, AnAccentIsBrighter) {
  LoadSound("Accent Pluck");
  EXPECT_GT(Strike(45, 120, 0).brightness, 1.5f * Strike(45, 60, 0).brightness);
}

// A club plays the lows in mono, so they have to survive that.
TEST_F(SoundsTest, ABassKeepsItsLowEndInMono) {
  int basses = 0;
  for (const auto& sound : FactorySounds()) {
    if (!juce::String(sound.name).contains("Bass")) continue;
    ++basses;
    LoadSound(sound.name);
    const auto audio = Render(2 * kRate, At(0, Note(33)));  // 55 Hz.
    audio::Filter left, right, mono;
    const audio::FilterSettings lows{.slope = audio::FilterSlope::k48, .cutoff_hz = 130.0f};
    float together = 0.0f, apart = 0.0f, all = 0.0f;
    for (int i = 0; i < kRate / 2; ++i) {
      const float l = audio.getSample(0, i), r = audio.getSample(1, i);
      const auto low = [&](audio::Filter& filter, float in) {
        const float out = filter.Process(in, lows, kRate, 1.0f);
        return out * out;
      };
      together += low(mono, (l + r) / 2.0f);
      apart += (low(left, l) + low(right, r)) / 2.0f;
      all += (l * l + r * r) / 2.0f;
    }
    EXPECT_GT(std::sqrt(together / apart), 0.8f) << sound.name;
    EXPECT_GT(std::sqrt(together / all), 0.35f) << sound.name;
    EXPECT_GT(std::sqrt(together / (kRate / 2.0f)), 0.05f) << sound.name;
  }
  EXPECT_GE(basses, 5);
}

TEST_F(SoundsTest, ALeadHoldsAndCutsThrough) {
  int leads = 0;
  for (const auto& sound : FactorySounds()) {
    if (!juce::String(sound.name).contains("Lead")) continue;
    ++leads;
    LoadSound(sound.name);
    const auto audio = Render(3 * kRate, At(0, Note(72)));  // 523 Hz.
    EXPECT_GT(audio.getRMSLevel(0, 2 * kRate, kRate), 0.5f * audio.getRMSLevel(0, 0, kRate))
        << sound.name;
    audio::Filter filter;
    const audio::FilterSettings highs{.type = audio::FilterType::kHighPass,
                                      .slope = audio::FilterSlope::k24,
                                      .cutoff_hz = 1500.0f};
    float high = 0.0f, all = 0.0f;
    for (int i = 0; i < audio.getNumSamples(); ++i) {
      const float in = audio.getSample(0, i);
      const float out = filter.Process(in, highs, kRate, 1.0f);
      high += out * out;
      all += in * in;
    }
    EXPECT_GT(std::sqrt(high / all), 0.2f) << sound.name;
  }
  EXPECT_GE(leads, 5);
}

}  // namespace
}  // namespace polymoon
