#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>
#include <vector>

#include "domains/media/libs/audio/plugin/fx_ids.h"
#include "domains/media/libs/audio/plugin/plugin.h"
#include "domains/media/libs/audio/testing/plugin_test.h"

// What every synth has to do, whatever it sounds like.
namespace audio::testing {
namespace {

TEST_F(PluginTest, NotesStartOnTheirSample) {
  const auto audio = Render(512, At(300, Note()));
  EXPECT_EQ(audio.getMagnitude(0, 300), 0.0f);
  EXPECT_GT(audio.getMagnitude(300, 212), 0.01f);
}

TEST_F(PluginTest, BlockSizeDoesNotChangeTheSound) {
  const auto whole = Render(512, At(100, Note()));
  plugin->reset();
  Render(100);
  const auto first = Render(1, At(0, Note()));
  const auto rest = Render(411);
  EXPECT_EQ(whole.getSample(0, 100), first.getSample(0, 0));
  for (int i = 0; i < 411; ++i) ASSERT_EQ(whole.getSample(0, 101 + i), rest.getSample(0, i)) << i;
}

TEST_F(PluginTest, MonoAndStereoCarryTheSameSignal) {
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

TEST_F(PluginTest, NoteOffAndAllNotesOffRelease) {
  for (const auto& off : {juce::MidiMessage::noteOff(1, 60), juce::MidiMessage::allNotesOff(1),
                          juce::MidiMessage::noteOn(1, 60, juce::uint8{0})}) {
    Render(512, At(0, Note()));
    EXPECT_GT(Render(512, At(0, off)).getMagnitude(0, 512), 0.01f);
    Render(kRate);
    EXPECT_EQ(Render(512).getMagnitude(0, 512), 0.0f);
  }
}

TEST_F(PluginTest, ThePedalHoldsANoteLikeItsKey) {
  const auto play = [&](bool pedal) {
    plugin->reset();
    auto midi = At(0, Note());
    if (pedal) {
      midi.addEvent(juce::MidiMessage::controllerEvent(1, 64, 127), 10);
      midi.addEvent(juce::MidiMessage::noteOff(1, 60), 100);
    }
    auto held = Render(kRate / 4, midi);
    auto let_go = Render(kRate / 4, At(0, pedal ? juce::MidiMessage::controllerEvent(1, 64, 0)
                                                : juce::MidiMessage::noteOff(1, 60)));
    return std::pair(std::move(held), std::move(let_go));
  };
  const auto key = play(false), pedal = play(true);
  for (int i = 0; i < kRate / 4; ++i) {
    ASSERT_EQ(key.first.getSample(0, i), pedal.first.getSample(0, i)) << i;
    ASSERT_EQ(key.second.getSample(0, i), pedal.second.getSample(0, i)) << i;
  }
}

TEST_F(PluginTest, AllSoundOffAndResetSilence) {
  Render(512, At(0, Note()));
  EXPECT_EQ(Render(512, At(0, juce::MidiMessage::allSoundOff(1))).getMagnitude(0, 512), 0.0f);
  Render(512, At(0, Note()));
  EXPECT_GT(Render(512).getMagnitude(0, 512), 0.01f);
  plugin->reset();
  EXPECT_EQ(Render(512).getMagnitude(0, 512), 0.0f);
}

// JUCE's wrappers add the bypass and call this in place of processBlock.
TEST_F(PluginTest, ANoteReleasedWhileBypassedDoesNotHang) {
  const auto bypassed = [&](int samples, juce::MidiBuffer midi) {
    juce::AudioBuffer<float> audio(2, samples);
    plugin->processBlockBypassed(audio, midi);
    return audio.getMagnitude(0, samples);
  };
  Render(512, At(0, Note()));
  EXPECT_EQ(bypassed(512, {}), 0.0f);  // A drum may be over in a second, held or not.
  EXPECT_GT(Render(512).getMagnitude(0, 512), 0.01f);  // Still held, so still there.
  EXPECT_EQ(bypassed(kRate, At(0, juce::MidiMessage::noteOff(1, 60))), 0.0f);
  EXPECT_EQ(Render(512).getMagnitude(0, 512), 0.0f);
}

// Wherever playback starts and whatever the host's blocks, a beat sounds the same.
TEST_F(PluginTest, ASyncedLfoFollowsTheSong) {
  const auto ids = [&] {
    juce::StringArray all;
    for (auto* parameter : plugin->getParameters())
      all.add(dynamic_cast<juce::RangedAudioParameter&>(*parameter).getParameterID());
    return all;
  }();
  if (!ids.contains("sync")) GTEST_SKIP() << "no LFO";
  PlayHead host;
  plugin->setPlayHead(&host);
  Parameter(ids.contains("lfo_level") ? "lfo_level" : "lfo_cutoff").setValueNotifyingHost(0.65f);
  auto& sync = dynamic_cast<juce::AudioParameterChoice&>(Parameter("sync"));
  // A second from beat 8, after a run-up from `from`.
  const auto beat = [&](double from, int block) {
    plugin->reset();
    std::vector<float> out;
    const double quarter = 60.0 / 150.0 * kRate;
    const int notes = juce::roundToInt((8.0 - from) * quarter);
    for (int at = 0; at < notes + kRate; at += block) {
      host.Play(150.0, from + at / quarter);
      const bool struck = notes >= at && notes < at + block;
      const auto audio = Render(block, struck ? At(notes - at, Note(36)) : juce::MidiBuffer());
      for (int i = 0; i < block; ++i)
        if (at + i >= notes && at + i < notes + kRate) out.push_back(audio.getSample(0, i));
    }
    return out;
  };
  const auto apart = [&](const std::vector<float>& a, const std::vector<float>& b) {
    float most = 0.0f;
    for (size_t i = 0; i < a.size(); ++i) most = std::max(most, std::abs(a[i] - b[i]));
    return most;
  };
  sync = 0;
  EXPECT_GT(apart(beat(5.0, 512), beat(7.3, 77)), 0.05f);
  sync = sync.choices.indexOf("1/4 dotted");
  auto& shape = dynamic_cast<juce::AudioParameterChoice&>(Parameter("shape"));
  for (int i = 0; i < shape.choices.size(); ++i) {
    shape = i;
    EXPECT_LT(apart(beat(5.0, 512), beat(7.3, 77)), 0.002f) << shape.getCurrentChoiceName();
    // Straight after a jump in the song, too.
    EXPECT_LT(apart(beat(5.0, 512), beat(8.0, 512)), 0.002f) << shape.getCurrentChoiceName();
  }
}

// Hosts ask from any thread, and may not have played anything since.
TEST_F(PluginTest, TheTailFollowsTheSettingsBeforeTheNextBlock) {
  Render(512);
  std::set<double> tails;
  for (float setting : {0.0f, 0.3f, 1.0f}) {
    for (auto* parameter : plugin->getParameters()) parameter->setValueNotifyingHost(setting);
    tails.insert(plugin->getTailLengthSeconds());
  }
  EXPECT_EQ(tails.size(), 3u);
}

TEST_F(PluginTest, AnySettingsStayFiniteAndBounded) {
  juce::Random random(1);
  for (int i = 0; i < 100; ++i) {
    for (auto* parameter : plugin->getParameters())
      parameter->setValueNotifyingHost(
          random.nextInt(3) == 0 ? static_cast<float>(random.nextInt(2)) : random.nextFloat());
    const auto audio = Render(4800, At(0, Note(random.nextInt(128))));
    for (int s = 0; s < audio.getNumSamples(); ++s) {
      ASSERT_TRUE(std::isfinite(audio.getSample(0, s))) << i;
      ASSERT_LE(std::abs(audio.getSample(0, s)), 1.0f) << i;  // Or it clips.
    }
  }
}

// For a synth with a delay and a reverb at the end of it.
class FxTest : public PluginTest {
 protected:
  void SetUp() override {
    for (auto* parameter : plugin->getParameters())
      if (dynamic_cast<juce::RangedAudioParameter&>(*parameter).getParameterID() == fx::kReverbOn)
        return;
    GTEST_SKIP() << "no effects";
  }

  void Set(const juce::String& id, float value) {
    auto& parameter = Parameter(id);
    parameter.setValueNotifyingHost(parameter.convertTo0to1(value));
  }
  float Peak(const juce::AudioBuffer<float>& audio) {
    return audio.getMagnitude(0, audio.getNumSamples());
  }
  // With whatever a note leaves behind it before it.
  float AfterANote(const juce::MidiMessage& end) {
    plugin->reset();
    Render(kRate / 2, At(0, Note()));
    Render(kRate, At(0, end));
    return Peak(Render(kRate));
  }
};

TEST_F(FxTest, BothStartOffWithTheirSettingsReady) {
  EXPECT_EQ(Parameter("delay_on").getValue(), 0.0f);
  EXPECT_EQ(Parameter("reverb_on").getValue(), 0.0f);
  EXPECT_EQ(AfterANote(juce::MidiMessage::noteOff(1, 60)), 0.0f);
  for (const char* id : {"delay_mix", "reverb_mix"}) EXPECT_GT(Parameter(id).getValue(), 0.1f);
}

TEST_F(FxTest, EachRingsOnAfterTheNoteHoweverItIsLetGo) {
  for (const char* effect : {"delay_on", "reverb_on"}) {
    Set(effect, 1.0f);
    for (const auto& end : {juce::MidiMessage::noteOff(1, 60), juce::MidiMessage::allNotesOff(1)})
      EXPECT_GT(AfterANote(end), 0.001f) << effect;
    Set(effect, 0.0f);
  }
}

TEST_F(FxTest, AllSoundOffAndResetSilenceThem) {
  for (const char* effect : {"delay_on", "reverb_on"}) Set(effect, 1.0f);
  EXPECT_EQ(AfterANote(juce::MidiMessage::allSoundOff(1)), 0.0f);
  Render(kRate / 2, At(0, Note()));
  plugin->reset();
  EXPECT_EQ(Peak(Render(kRate)), 0.0f);
}

TEST_F(FxTest, TheDelayIsAsLongAsItSaysAtAnyRate) {
  PlayHead host;
  plugin->setPlayHead(&host);
  host.Play(150.0, 0.0);
  Set("delay_mix", 1.0f);
  Set("delay_feedback", 0.0f);
  Set("delay_time", 0.25f);
  auto& sync = dynamic_cast<juce::AudioParameterChoice&>(Parameter("delay_sync"));
  EXPECT_EQ(sync.choices.indexOf("1 bar"), 1) << "Longer ones are more than it has room for";
  for (const int rate : {48000, 96000}) {
    plugin->prepareToPlay(rate, 512);
    Set("delay_on", 0.0f);
    const auto dry = Render(rate, At(0, Note()));
    Set("delay_on", 1.0f);
    for (const auto& [note, late] : {std::pair{"Off", rate / 4}, {"1/8", rate / 5}}) {
      sync = sync.choices.indexOf(note);
      plugin->reset();
      const auto echo = Render(rate, At(0, Note()));
      EXPECT_EQ(echo.getMagnitude(0, late), 0.0f) << note;
      for (int i = late; i < rate; ++i)
        ASSERT_NEAR(echo.getSample(1, i), dry.getSample(1, i - late), 1e-6f) << note << " " << i;
    }
  }
}

TEST_F(FxTest, EveryKnobIsHeard) {
  for (const char* effect : {"delay_on", "reverb_on"}) Set(effect, 1.0f);
  Set("delay_sync", 0.0f);
  const auto play = [&] {
    plugin->reset();
    return Render(kRate, At(0, Note()));
  };
  const auto before = play();
  for (auto* parameter : plugin->getParameters()) {
    const auto id = dynamic_cast<juce::RangedAudioParameter&>(*parameter).getParameterID();
    if (!id.startsWith("delay_") && !id.startsWith("reverb_")) continue;
    const float was = parameter->getValue();
    parameter->setValueNotifyingHost(was > 0.5f ? 0.1f : 0.9f);
    auto after = play();
    for (int c = 0; c < 2; ++c) after.addFrom(c, 0, before, c, 0, kRate, -1.0f);
    EXPECT_GT(Peak(after), 0.005f) << id;
    parameter->setValueNotifyingHost(was);
  }
}

TEST_F(FxTest, TheTailCoversThem) {
  const double alone = plugin->getTailLengthSeconds();
  Set("delay_sync", 0.0f);
  Set("delay_time", 0.4f);
  std::vector<double> tails;
  for (const auto& [delay, reverb] : {std::pair{1.0f, 0.0f}, {0.0f, 1.0f}, {1.0f, 1.0f}}) {
    Set("delay_on", delay);
    Set("reverb_on", reverb);
    plugin->reset();
    const float loud = Peak(Render(kRate, At(0, Note())));
    Render(kRate, At(0, juce::MidiMessage::noteOff(1, 60)));
    const double tail = plugin->getTailLengthSeconds();
    tails.push_back(tail - alone);
    EXPECT_GT(tail, alone + 1.0);
    EXPECT_LT(tail, 20.0);
    Render(juce::roundToInt(tail * kRate) - kRate);
    EXPECT_LT(Peak(Render(kRate)), 1e-4f * loud) << delay << reverb;
  }
  EXPECT_NEAR(tails[2], tails[0] + tails[1], 0.2) << "The last echo rings in the reverb";
}

TEST_F(FxTest, TheTailHasRoomForWhatChangesUnderIt) {
  PlayHead host;
  plugin->setPlayHead(&host);
  Set("delay_on", 1.0f);
  Set("delay_feedback", 0.2f);
  const auto quiet_after = [&](double tail) {
    Render(juce::roundToInt(tail * kRate));
    return Peak(Render(kRate));
  };
  host.Play(150.0, 0.0);
  float loud = Peak(Render(kRate, At(0, Note())));
  Render(512, At(0, juce::MidiMessage::noteOff(1, 60)));
  double tail = plugin->getTailLengthSeconds();
  host.Play(40.0, 0.0);
  EXPECT_LT(quiet_after(tail), 1e-4f * loud) << "A slower song";

  Set("delay_sync", 0.0f);
  Set("delay_time", 3.0f);
  plugin->reset();
  loud = Peak(Render(kRate, At(0, Note())));
  Render(512, At(0, juce::MidiMessage::noteOff(1, 60)));
  Set("delay_time", 0.05f);
  tail = plugin->getTailLengthSeconds();
  EXPECT_LT(quiet_after(tail), 1e-4f * loud) << "A shorter time";
}

// Its other settings do nothing without it.
TEST_F(FxTest, ASoundThatSetsAnEffectHasItOn) {
  auto& presets = dynamic_cast<Plugin&>(*plugin).presets();
  std::set<juce::String> heard;
  for (const auto& sound : presets.All()) {
    ASSERT_TRUE(presets.Load(sound));
    for (const juce::String effect : {"delay_", "reverb_"}) {
      const bool on = Parameter(effect + "on").getValue() > 0.5f;
      if (on) heard.insert(effect);
      for (auto* parameter : plugin->getParameters()) {
        const auto id = dynamic_cast<juce::RangedAudioParameter&>(*parameter).getParameterID();
        if (!on && id.startsWith(effect))
          EXPECT_NEAR(parameter->getValue(), parameter->getDefaultValue(), 1e-6f)
              << sound.name << " " << id;
      }
    }
  }
  EXPECT_EQ(heard.size(), 2u);
}

TEST_F(FxTest, TheTailAlwaysEnds) {
  for (auto* parameter : plugin->getParameters()) parameter->setValueNotifyingHost(1.0f);
  EXPECT_LT(plugin->getTailLengthSeconds(), 3600.0);
}

// A host may stop calling a synth once its tail is over, and what it had left would start the
// next note.
TEST_F(FxTest, TheTailCoversOneTurnedOffAsItRings) {
  for (auto* parameter : plugin->getParameters()) {
    const auto id = dynamic_cast<juce::RangedAudioParameter&>(*parameter).getParameterID();
    if (id.startsWith("release")) Set(id, 0.01f);
  }
  const double alone = plugin->getTailLengthSeconds();
  for (const char* effect : {"delay_on", "reverb_on"}) {
    Set(effect, 1.0f);
    plugin->reset();
    Render(kRate / 2, At(0, Note()));
    Render(kRate / 5, At(0, juce::MidiMessage::noteOff(1, 60)));
    ASSERT_GT(Peak(Render(kRate / 2)), 0.001f) << effect;
    Set(effect, 0.0f);
    Render(juce::roundToInt(std::ceil(plugin->getTailLengthSeconds() * kRate)));
    EXPECT_EQ(Peak(Render(kRate / 10)), 0.0f) << effect;
    EXPECT_EQ(plugin->getTailLengthSeconds(), alone) << effect;
  }
}

TEST_F(FxTest, TheyPlayInMonoToo) {
  juce::AudioProcessor::BusesLayout mono;
  mono.outputBuses.add(juce::AudioChannelSet::mono());
  ASSERT_TRUE(plugin->setBusesLayout(mono));
  plugin->prepareToPlay(kRate, 512);
  for (const char* effect : {"delay_on", "reverb_on"}) Set(effect, 1.0f);
  EXPECT_GT(AfterANote(juce::MidiMessage::noteOff(1, 60)), 0.001f);
}

}  // namespace
}  // namespace audio::testing
