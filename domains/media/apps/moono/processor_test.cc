#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <array>
#include <cmath>

#include "domains/media/apps/moono/chances.h"
#include "domains/media/apps/moono/factory_sounds.h"
#include "domains/media/apps/moono/parameters.h"
#include "domains/media/libs/audio/plugin/plugin.h"
#include "domains/media/libs/audio/testing/plugin_test.h"

namespace moono {
namespace {

constexpr int kRate = audio::testing::kRate;

using ProcessorTest = audio::testing::PluginTest;

TEST_F(ProcessorTest, IsAnInstrument) {
  EXPECT_EQ(plugin->getName(), "Moono");
  EXPECT_TRUE(plugin->acceptsMidi());
  EXPECT_EQ(plugin->getTotalNumInputChannels(), 0);
  EXPECT_EQ(plugin->getTotalNumOutputChannels(), 2);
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

// However long the sequencer holds each note, and right after a kick or not.
TEST_F(ProcessorTest, EveryNoteOfAPsyBassLineStartsTheSame) {
  const auto& sounds = FactorySounds();
  const auto bass = std::ranges::find_if(
      sounds, [](const auto& sound) { return juce::String(sound.name) == "Psy Bass"; });
  ASSERT_NE(bass, sounds.end());
  for (const auto& [id, value] : bass->settings) {
    auto& parameter = Parameter(id);
    parameter.setValueNotifyingHost(parameter.convertTo0to1(value));
  }
  struct Line {
    int bpm;
    int root;
  };
  // Psytrance on A1, then darkpsy: faster than a note's decay, and three cycles to a note.
  for (const auto [bpm, root] : {Line{145, 33}, Line{165, 33}, Line{165, 24}}) {
    const int step = kRate * 60 / bpm / 4;
    for (double held : {0.5, 1.0, 1.2}) {
      // Notes that overlap need a key each, or letting go of one would end the next.
      const int keys = held > 1.0 ? 2 : 1;
      juce::MidiBuffer line;
      for (int i = 0; i < 16; ++i) {
        if (i % 4 == 0) continue;  // The kick.
        line.addEvent(Note(root + i % keys), i * step);
        line.addEvent(juce::MidiMessage::noteOff(1, root + i % keys),
                      static_cast<int>((i + held) * step));
      }
      plugin->reset();
      const auto out = Render(18 * step, line);
      EXPECT_GT(out.getMagnitude(step, step), 0.2f);
      for (int i = 2; i < 16; ++i) {
        if (i % 4 == 0) continue;
        const int first = i % keys == 0 && keys == 2 ? 2 : 1;
        const auto apart = [&](int from, int to) {
          float most = 0.0f;
          for (int at = from; at < to; ++at)
            most = std::max(most, std::abs(out.getSample(0, i * step + at) -
                                           out.getSample(0, first * step + at)));
          return most;
        };
        const int faded = kRate / 500;  // What's left of a cut note goes in 2 ms.
        EXPECT_LT(apart(0, faded), 0.03f) << bpm << " BPM, note " << i << " held for " << held;
        EXPECT_LT(apart(faded + 1, step / 2), 1e-4f)
            << bpm << " BPM, note " << i << " held for " << held;
      }
    }
  }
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
  Render(4800, At(0, Note()));
  EXPECT_GT(Render(4800).getMagnitude(0, 4800), 0.05f);
  Render(4800, turn(127));
  EXPECT_LT(Render(4800).getMagnitude(0, 4800), 0.001f);
  Render(4800, turn(0));
  EXPECT_GT(Render(4800).getMagnitude(0, 4800), 0.05f);
}

TEST_F(ProcessorTest, TheModWheelIsHeardWhileBypassedAndKeptWhenTheRateChanges) {
  Parameter("wheel_level").setValueNotifyingHost(0.0f);
  juce::AudioBuffer<float> audio(plugin->getTotalNumOutputChannels(), 512);
  auto midi = At(0, juce::MidiMessage::controllerEvent(1, 1, 127));
  plugin->processBlockBypassed(audio, midi);
  plugin->prepareToPlay(2 * kRate, 512);
  EXPECT_LT(Render(9600, At(0, Note())).getMagnitude(0, 9600), 0.001f);
}

class SoundsTest : public ProcessorTest {
 protected:
  void LoadSound(const char* name) {
    ASSERT_TRUE(dynamic_cast<audio::Plugin&>(*plugin).presets().Load({name, true})) << name;
  }
};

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
  EXPECT_GE(found, 9);
}

// Brighter, and not only louder.
TEST_F(SoundsTest, AnAccentIsBrighter) {
  LoadSound("Accent Bass");
  EXPECT_GT(Strike(45, 120, 0).brightness, 1.5f * Strike(45, 60, 0).brightness);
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
  EXPECT_EQ(
      ids.joinIntoString(" "),
      "wave tune unison detune width sub_shape sub_octave sub_level noise_level glide "
      "glide_mode "
      "filter_type filter_slope cutoff resonance filter_key_track filter_drive rate shape sync "
      "attack decay sustain release attack_2 decay_2 sustain_2 release_2 retrigger level "
      "lfo_tune lfo_width lfo_cutoff lfo_resonance lfo_level lfo_sub_level "
      "lfo_noise_level "
      "envelope_tune envelope_width envelope_cutoff envelope_resonance envelope_level "
      "envelope_sub_level envelope_noise_level "
      "envelope_2_tune envelope_2_width envelope_2_cutoff envelope_2_resonance envelope_2_level "
      "envelope_2_sub_level envelope_2_noise_level "
      "velocity_tune velocity_width velocity_cutoff velocity_resonance velocity_level "
      "velocity_sub_level velocity_noise_level "
      "wheel_tune wheel_width wheel_cutoff wheel_resonance wheel_level "
      "wheel_sub_level wheel_noise_level "
      "delay_on delay_sync delay_time delay_feedback delay_ping_pong delay_mix "
      "reverb_on reverb_size reverb_decay reverb_damping reverb_mix");
}

// An Audio Unit numbers its parameters in the order of their versions, so one
// added later needs a later version to leave the others' automation alone.
TEST_F(ProcessorTest, LaterParametersHaveLaterVersions) {
  for (auto* parameter : plugin->getParameters()) {
    const auto id = dynamic_cast<juce::RangedAudioParameter&>(*parameter).getParameterID();
    const bool later = id.contains("sub_") || id == "glide_mode";
    const bool played = id.startsWith("velocity_") || id.startsWith("wheel_");
    const bool effect = id.startsWith("delay_") || id.startsWith("reverb_");
    const int version = effect                             ? 11
                        : played                           ? 10
                        : id.contains("noise")             ? 9
                        : id == "unison" || id == "detune" ? 8
                        : id.contains("_2")                ? 7
                        : id == "retrigger"                ? 6
                        : id == "sync"                     ? 5
                        : id.startsWith("filter_")         ? 4
                        : id == "shape"                    ? 3
                        : later                            ? 2
                                                           : 1;
    EXPECT_EQ(parameter->getVersionHint(), version) << id;
  }
}

TEST_F(ProcessorTest, AnOlderSessionOpensAsItSounded) {
  juce::MemoryBlock saved;
  plugin->getStateInformation(saved);
  const auto xml =
      juce::AudioProcessor::getXmlFromBinary(saved.getData(), static_cast<int>(saved.getSize()));
  for (const char* id : {"sub_shape",
                         "sub_octave",
                         "sub_level",
                         "glide_mode",
                         "lfo_sub_level",
                         "envelope_sub_level",
                         "shape",
                         "sync",
                         "filter_type",
                         "filter_slope",
                         "filter_key_track",
                         "filter_drive",
                         "retrigger",
                         "unison",
                         "detune",
                         "attack_2",
                         "decay_2",
                         "sustain_2",
                         "release_2",
                         "envelope_2_tune",
                         "envelope_2_width",
                         "envelope_2_cutoff",
                         "envelope_2_resonance",
                         "envelope_2_level",
                         "envelope_2_sub_level",
                         "noise_level",
                         "lfo_noise_level",
                         "envelope_noise_level",
                         "envelope_2_noise_level",
                         "velocity_cutoff",
                         "wheel_cutoff"}) {
    auto* parameter = xml->getChildByAttribute("id", id);
    ASSERT_NE(parameter, nullptr) << id;
    xml->removeChildElement(parameter, true);
    Parameter(id).setValueNotifyingHost(1.0f);
  }
  juce::AudioProcessor::copyXmlToBinary(*xml, saved);
  plugin->setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
  EXPECT_EQ(Parameter("sub_level").getCurrentValueAsText(), "0%");
  EXPECT_EQ(Parameter("lfo_sub_level").getCurrentValueAsText(), "0%");
  EXPECT_EQ(Parameter("envelope_sub_level").getCurrentValueAsText(), "0%");
  EXPECT_EQ(Parameter("noise_level").getCurrentValueAsText(), "0%");
  EXPECT_EQ(Parameter("lfo_noise_level").getCurrentValueAsText(), "0%");
  EXPECT_EQ(Parameter("envelope_noise_level").getCurrentValueAsText(), "0%");
  for (const Route& route : kRoutes)
    EXPECT_EQ(Parameter(route.ids[kSecondEnvelope.index]).getValue(), 0.5f) << route.id;
  for (const char* id : {"velocity_cutoff", "wheel_cutoff"})
    EXPECT_EQ(Parameter(id).getCurrentValueAsText(), "0.00 oct") << id;
  EXPECT_EQ(Parameter("glide_mode").getCurrentValueAsText(), "Legato");
  EXPECT_EQ(Parameter("shape").getCurrentValueAsText(), "Triangle");
  EXPECT_EQ(Parameter("sync").getCurrentValueAsText(), "Off");
  EXPECT_EQ(Parameter("retrigger").getCurrentValueAsText(), "Off");
  EXPECT_EQ(Parameter("unison").getCurrentValueAsText(), "Off");
  EXPECT_EQ(Parameter("filter_type").getCurrentValueAsText(), "Low-pass");
  EXPECT_EQ(Parameter("filter_slope").getCurrentValueAsText(), "12 dB/oct");
  EXPECT_EQ(Parameter("filter_key_track").getCurrentValueAsText(), "0%");
  EXPECT_EQ(Parameter("filter_drive").getCurrentValueAsText(), "0.0 dB");
}

TEST_F(ProcessorTest, PortamentoCanBeAutomated) {
  Parameter("cutoff").setValueNotifyingHost(1.0f);
  Parameter("release").setValueNotifyingHost(0.0f);
  const auto set = [&](const char* id, float value) {
    auto& parameter = Parameter(id);
    parameter.setValueNotifyingHost(parameter.convertTo0to1(value));
  };
  // Cycles in the first 100 ms of A5, played apart from the A3 before it.
  const auto cycles = [&] {
    plugin->reset();
    Render(4800, At(0, Note(57)));
    Render(4800, At(0, juce::MidiMessage::noteOff(1, 57)));
    const auto audio = Render(4800, At(0, Note(81)));
    Render(4800, At(0, juce::MidiMessage::noteOff(1, 81)));
    int count = 0;
    for (int i = 1; i < 4800; ++i)
      count += audio.getSample(0, i - 1) < 0 && audio.getSample(0, i) >= 0;
    return count;
  };
  set("glide", 1.0f);
  EXPECT_NEAR(cycles(), 88, 2);
  set("glide_mode", 1);
  EXPECT_LT(cycles(), 50);
  set("glide", 0.0f);
  EXPECT_NEAR(cycles(), 88, 2);
  set("glide", 1.0f);
  EXPECT_LT(cycles(), 50);
  set("glide_mode", 0);
  EXPECT_NEAR(cycles(), 88, 2);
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
  set(id::kGlideMode, 1);
  set(id::kSubShape, 2);
  set(id::kSubOctave, 1);
  set(id::kSubLevel, 0.35f);
  set(id::kNoiseLevel, 0.25f);
  set(id::kFilterType, 2);
  set(id::kFilterSlope, 1);
  set(id::kCutoff, 300);
  set(id::kResonance, 0.2f);
  set(id::kKeyTrack, 0.45f);
  set(id::kDrive, 9);
  set(id::kTune, -5);
  set(id::kUnison, 4);
  set(id::kDetune, 33);
  set(id::kWidth, 0.8f);
  set(id::kRate, 4);
  set(id::kShape, 4);
  set(id::kSync, 11);
  set(id::kAttack, 0.4f);
  set(id::kDecay, 0.5f);
  set(id::kSustain, 0.6f);
  set(id::kRelease, 0.7f);
  set(id::kSecondAttack, 0.8f);
  set(id::kSecondDecay, 0.9f);
  set(id::kSecondSustain, 0.15f);
  set(id::kSecondRelease, 1.1f);
  set(id::kLevel, -20);
  float depth = 0.0f;
  for (const Source& source : kSources)
    for (const Route& route : kRoutes) set(route.ids[source.index], depth += 0.02f);
  const Patch patch = PatchReader(state).Read();
  EXPECT_EQ(patch.wave, Wave::kTriangle);
  EXPECT_NEAR(patch.glide_s, 0.1f, 1e-3f);
  EXPECT_TRUE(patch.glide_always);
  EXPECT_EQ(patch.sub_wave, Wave::kSine);
  EXPECT_EQ(patch.sub_octave, 2);
  EXPECT_NEAR(patch.sub_level, 0.35f, 1e-3f);
  EXPECT_NEAR(patch.noise_level, 0.25f, 1e-3f);
  EXPECT_EQ(patch.filter_type, FilterType::kBandPass);
  EXPECT_EQ(patch.filter_slope, FilterSlope::k24);
  EXPECT_NEAR(patch.cutoff_hz, 300, 0.1f);
  EXPECT_NEAR(patch.resonance, 0.2f, 1e-3f);
  EXPECT_NEAR(patch.key_track, 0.45f, 1e-3f);
  EXPECT_NEAR(patch.drive_db, 9, 1e-3f);
  EXPECT_NEAR(patch.tune_semitones, -5, 1e-3f);
  EXPECT_EQ(patch.unison, 5);
  EXPECT_NEAR(patch.detune_cents, 33, 1e-3f);
  EXPECT_NEAR(patch.pulse_width, 0.8f, 1e-3f);
  EXPECT_NEAR(patch.lfo_hz, 4, 1e-3f);
  EXPECT_EQ(patch.lfo_shape, LfoShape::kRandom);
  EXPECT_EQ(patch.lfo_sync, 11);
  EXPECT_NEAR(patch.lfo.tune_semitones, 0.02f, 1e-3f);
  EXPECT_NEAR(patch.lfo.pulse_width, 0.04f, 1e-3f);
  EXPECT_NEAR(patch.lfo.cutoff_octaves, 0.06f, 1e-3f);
  EXPECT_NEAR(patch.lfo.resonance, 0.08f, 1e-3f);
  EXPECT_NEAR(patch.lfo.level_db, 0.10f, 1e-3f);
  EXPECT_NEAR(patch.lfo.sub_level, 0.12f, 1e-3f);
  EXPECT_NEAR(patch.lfo.noise_level, 0.14f, 1e-3f);
  EXPECT_NEAR(patch.envelope.tune_semitones, 0.16f, 1e-3f);
  EXPECT_NEAR(patch.envelope.pulse_width, 0.18f, 1e-3f);
  EXPECT_NEAR(patch.envelope.cutoff_octaves, 0.20f, 1e-3f);
  EXPECT_NEAR(patch.envelope.resonance, 0.22f, 1e-3f);
  EXPECT_NEAR(patch.envelope.level_db, 0.24f, 1e-3f);
  EXPECT_NEAR(patch.envelope.sub_level, 0.26f, 1e-3f);
  EXPECT_NEAR(patch.envelope.noise_level, 0.28f, 1e-3f);
  EXPECT_NEAR(patch.attack_s, 0.4f, 1e-3f);
  EXPECT_NEAR(patch.decay_s, 0.5f, 1e-3f);
  EXPECT_NEAR(patch.sustain, 0.6f, 1e-3f);
  EXPECT_NEAR(patch.release_s, 0.7f, 1e-3f);
  EXPECT_NEAR(patch.second_envelope.tune_semitones, 0.30f, 1e-3f);
  EXPECT_NEAR(patch.second_envelope.pulse_width, 0.32f, 1e-3f);
  EXPECT_NEAR(patch.second_envelope.cutoff_octaves, 0.34f, 1e-3f);
  EXPECT_NEAR(patch.second_envelope.resonance, 0.36f, 1e-3f);
  EXPECT_NEAR(patch.second_envelope.level_db, 0.38f, 1e-3f);
  EXPECT_NEAR(patch.second_envelope.sub_level, 0.40f, 1e-3f);
  EXPECT_NEAR(patch.second_envelope.noise_level, 0.42f, 1e-3f);
  EXPECT_NEAR(patch.second.attack_s, 0.8f, 1e-3f);
  EXPECT_NEAR(patch.second.decay_s, 0.9f, 1e-3f);
  EXPECT_NEAR(patch.second.sustain, 0.15f, 1e-3f);
  EXPECT_NEAR(patch.second.release_s, 1.1f, 1e-3f);
  EXPECT_NEAR(patch.by_velocity.tune_semitones, 0.44f, 1e-3f);
  EXPECT_NEAR(patch.by_velocity.noise_level, 0.56f, 1e-3f);
  EXPECT_NEAR(patch.by_wheel.tune_semitones, 0.58f, 1e-3f);
  EXPECT_NEAR(patch.by_wheel.noise_level, 0.70f, 1e-3f);
  EXPECT_NEAR(patch.level, 0.1f, 1e-3f);
}

TEST_F(ProcessorTest, ValuesReadInTheirUnits) {
  const auto reads = [&](const char* id, float value) {
    auto& parameter = Parameter(id);
    return parameter.getText(parameter.convertTo0to1(value), 0).toStdString();
  };
  EXPECT_EQ(reads("wave", 1), "Pulse");
  EXPECT_EQ(reads("sub_shape", 0), "Square");
  EXPECT_EQ(reads("shape", 4), "S & H");
  EXPECT_EQ(reads("sync", 11), "1/8");
  for (int i = 0; i < 4; ++i)
    EXPECT_EQ(reads("filter_type", static_cast<float>(i)),
              (std::array{"Low-pass", "High-pass", "Band-pass", "Notch"}[static_cast<size_t>(i)]));
  for (int i = 0; i < 3; ++i)
    EXPECT_EQ(reads("filter_slope", static_cast<float>(i)),
              (std::array{"12 dB/oct", "24 dB/oct", "48 dB/oct"}[static_cast<size_t>(i)]));
  EXPECT_EQ(reads("unison", 0), "Off");
  EXPECT_EQ(reads("unison", 6), "7");
  EXPECT_EQ(reads("detune", 12.5f), "12.5 ct");
  EXPECT_EQ(reads("sub_octave", 1), "-2 oct");
  EXPECT_EQ(reads("sub_level", 0.4f), "40%");
  EXPECT_EQ(reads("glide_mode", 1), "Always");
  EXPECT_EQ(reads("attack", 0.24f), "240 ms");
  EXPECT_EQ(reads("attack", 0.9999f), "1.00 s");
  EXPECT_EQ(reads("cutoff", 440), "440 Hz");
  EXPECT_EQ(reads("cutoff", 1200), "1.20 kHz");
  EXPECT_EQ(reads("sustain", 0.6f), "60%");
  EXPECT_EQ(reads("rate", 0.6f), "0.60 Hz");
  EXPECT_EQ(reads("tune", -7), "-7.00 st");
  EXPECT_EQ(reads("envelope_cutoff", 2), "+2.00 oct");
  EXPECT_EQ(reads("lfo_width", -0.2f), "-20%");
  EXPECT_EQ(reads("lfo_level", 6), "+6.00 dB");
  EXPECT_EQ(reads("lfo_tune", -0.001f), "0.00 st");
  EXPECT_EQ(reads("level", -6), "-6.0 dB");
  EXPECT_EQ(reads("level", -60), "Off");
}

// The editor draws a depth against its control's travel.
TEST_F(ProcessorTest, EveryRouteSpansItsControl) {
  for (const Route& route : kRoutes) {
    const auto range = Parameter(route.id).getNormalisableRange();
    const float travel = juce::String(route.id) == id::kCutoff ? std::log2(range.end / range.start)
                                                               : range.end - range.start;
    EXPECT_NEAR(route.span, travel, 1e-3f) << route.id;
  }
}

}  // namespace
}  // namespace moono
