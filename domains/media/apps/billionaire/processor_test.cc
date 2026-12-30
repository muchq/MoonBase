#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <map>
#include <memory>
#include <set>
#include <vector>

#include "domains/media/apps/billionaire/factory_sounds.h"
#include "domains/media/apps/billionaire/parameters.h"
#include "domains/media/apps/billionaire/synth.h"
#include "domains/media/libs/audio/dsp/filter.h"
#include "domains/media/libs/audio/dsp/song.h"
#include "domains/media/libs/audio/plugin/plugin.h"
#include "domains/media/libs/audio/presets/presets.h"
#include "domains/media/libs/audio/testing/plugin_test.h"
#include "domains/media/libs/audio/testing/signal.h"

namespace billionaire {
namespace {

using ProcessorTest = audio::testing::PluginTest;
constexpr int kRate = audio::testing::kRate;

juce::MidiBuffer Chord() {
  juce::MidiBuffer midi;
  for (int note : {48, 55, 64, 71})
    midi.addEvent(juce::MidiMessage::noteOn(1, note, juce::uint8{100}), 0);
  return midi;
}

class ParametersTest : public ::testing::Test {
 protected:
  const juce::ScopedJuceInitialiser_GUI juce_;
  juce::AudioProcessorGraph host;
  juce::AudioProcessorValueTreeState state{host, nullptr, "Billionaire", CreateParameters()};
  const PatchReader reader{state};
};

// Every knob reaches the engine, and only its own part of it.
TEST_F(ParametersTest, EachParameterChangesThePatch) {
  EXPECT_EQ(reader.Read(), Patch());
  std::vector<Patch> seen{reader.Read()};
  for (auto* parameter : host.getParameters()) {
    // The effects have a part of their own: see FxTest.
    const auto id = dynamic_cast<juce::RangedAudioParameter&>(*parameter).getParameterID();
    if (id.startsWith("delay_") || id.startsWith("reverb_")) continue;
    const float before = parameter->getValue();
    parameter->setValueNotifyingHost(before > 0.5f ? 0.0f : 1.0f);
    for (const Patch& other : seen) EXPECT_NE(reader.Read(), other) << parameter->getName(64);
    seen.push_back(reader.Read());
    parameter->setValueNotifyingHost(before);
    EXPECT_EQ(reader.Read(), seen.front()) << parameter->getName(64);
  }
}

TEST_F(ParametersTest, ARatioReadsAsWhatItMultipliesBy) {
  auto& ratio = *state.getParameter("ratio_2");
  auto& fine = *state.getParameter("fine_2");
  for (const char* text : {"0.5", "1", "2", "14", "16"}) {
    ratio.setValueNotifyingHost(ratio.getValueForText(text));
    EXPECT_EQ(ratio.getCurrentValueAsText(), text);
    EXPECT_EQ(reader.Read().operators[1].ratio(), juce::String(text).getFloatValue());
  }
  ratio.setValueNotifyingHost(ratio.getValueForText("3"));
  fine.setValueNotifyingHost(fine.getValueForText("+0.500"));
  EXPECT_EQ(fine.getCurrentValueAsText(), "+0.500");
  EXPECT_NEAR(reader.Read().operators[1].ratio(), 3.5f, 1e-3f);
}

// Projects store them.
TEST_F(ProcessorTest, ParameterIdsAndChoicesAreStable) {
  juce::StringArray ids, choices;
  for (auto* parameter : plugin->getParameters()) {
    ids.add(dynamic_cast<juce::RangedAudioParameter&>(*parameter).getParameterID());
    if (const auto* choice = dynamic_cast<juce::AudioParameterChoice*>(parameter))
      choices.add(ids[ids.size() - 1] + ": " + choice->choices.joinIntoString("|"));
  }
  EXPECT_EQ(
      ids.joinIntoString(" "),
      "wave_1 ratio_1 fine_1 level_1 attack_1 decay_1 sustain_1 release_1 wave_2 ratio_2 fine_2 "
      "level_2 attack_2 decay_2 sustain_2 release_2 wave_3 ratio_3 fine_3 level_3 attack_3 "
      "decay_3 sustain_3 release_3 wave_4 ratio_4 fine_4 level_4 attack_4 decay_4 sustain_4 "
      "release_4 algorithm feedback tune voice_mode glide velocity filter_type filter_slope cutoff "
      "resonance filter_drive filter_key_track distortion tone clean_sub level spread shape "
      "sync rate run shape_2 sync_2 rate_2 run_2 lfo_tune lfo_ratio_1 lfo_fine_1 lfo_level_1 "
      "lfo_ratio_2 lfo_fine_2 lfo_level_2 lfo_ratio_3 lfo_fine_3 lfo_level_3 lfo_ratio_4 "
      "lfo_fine_4 lfo_level_4 lfo_feedback lfo_cutoff lfo_resonance lfo_drive lfo_distortion "
      "lfo_tone lfo_level lfo_spread lfo_2_tune lfo_2_ratio_1 lfo_2_fine_1 lfo_2_level_1 "
      "lfo_2_ratio_2 lfo_2_fine_2 lfo_2_level_2 lfo_2_ratio_3 lfo_2_fine_3 lfo_2_level_3 "
      "lfo_2_ratio_4 lfo_2_fine_4 lfo_2_level_4 lfo_2_feedback lfo_2_cutoff lfo_2_resonance "
      "lfo_2_drive lfo_2_distortion lfo_2_tone lfo_2_level lfo_2_spread "
      "delay_on delay_sync delay_time delay_feedback delay_ping_pong delay_mix "
      "reverb_on reverb_size reverb_decay reverb_damping reverb_mix");
  EXPECT_EQ(choices.joinIntoString("\n"),
            "wave_1: Sine|Half|Triangle|Saw|Square\n"
            "wave_2: Sine|Half|Triangle|Saw|Square\n"
            "wave_3: Sine|Half|Triangle|Saw|Square\n"
            "wave_4: Sine|Half|Triangle|Saw|Square\n"
            "algorithm: 4>3>2>1|3+4>2>1|3>2>1, 4>1|4>3>1, 2>1|2>1, 4>3|4>1+2+3|4>3, 2, 1|4, 3, 2, "
            "1|4>3>2, 1\n"
            "voice_mode: Poly|Mono|Legato\n"
            "filter_type: Off|Low-pass|High-pass|Band-pass|Notches\n"
            "filter_slope: 12 dB/oct|24 dB/oct\n"
            "clean_sub: Off|On\n"
            "shape: Triangle|Square|Saw Up|Saw Down|S & H|Smooth|Perlin|Walk|Coin Flip\n"
            "sync: Off|4 bars|2 bars|1 bar|1/2 dotted|1/2|1/2 triplet|1/4 dotted|1/4|1/4 "
            "triplet|1/8 dotted|1/8|1/8 triplet|1/16 dotted|1/16|1/16 triplet|1/32 "
            "dotted|1/32|1/32 triplet\n"
            "run: Free|Note|Once\n"
            "shape_2: Triangle|Square|Saw Up|Saw Down|S & H|Smooth|Perlin|Walk|Coin Flip\n"
            "sync_2: Off|4 bars|2 bars|1 bar|1/2 dotted|1/2|1/2 triplet|1/4 dotted|1/4|1/4 "
            "triplet|1/8 dotted|1/8|1/8 triplet|1/16 dotted|1/16|1/16 triplet|1/32 "
            "dotted|1/32|1/32 triplet\n"
            "run_2: Free|Note|Once\n"
            "delay_on: Off|On\n"
            "delay_sync: Off|1 bar|1/2 dotted|1/2|1/2 triplet|1/4 dotted|1/4|1/4 triplet|1/8 "
            "dotted|1/8|1/8 triplet|1/16 dotted|1/16|1/16 triplet|1/32 dotted|1/32|1/32 triplet\n"
            "delay_ping_pong: Off|On\n"
            "reverb_on: Off|On");
}

TEST_F(ParametersTest, EachVoiceModeIsReadAsItIsNamed) {
  auto& mode = *state.getParameter("voice_mode");
  for (const auto& [name, expected] : {std::pair("Poly", VoiceMode::kPoly),
                                       {"Mono", VoiceMode::kMono},
                                       {"Legato", VoiceMode::kLegato}}) {
    mode.setValueNotifyingHost(mode.getValueForText(name));
    EXPECT_EQ(reader.Read().voice_mode, expected) << name;
  }
}

TEST_F(ProcessorTest, LaterParametersHaveLaterVersions) {
  for (auto* parameter : plugin->getParameters()) {
    const auto id = dynamic_cast<juce::RangedAudioParameter&>(*parameter).getParameterID();
    const bool effect = id.startsWith("delay_") || id.startsWith("reverb_");
    const int version = effect ? 3 : id == "voice_mode" ? 2 : 1;
    EXPECT_EQ(parameter->getVersionHint(), version) << id;
  }
}

TEST_F(ProcessorTest, TheTailIsTheLongestReleaseThatIsHeard) {
  const auto release = [&](const char* id, float seconds) {
    Parameter(id).setValueNotifyingHost(Parameter(id).convertTo0to1(seconds));
  };
  release("release_1", 0.5f);
  release("release_2", 4.0f);
  EXPECT_NEAR(plugin->getTailLengthSeconds(), 0.5, 1e-3);
  Parameter("algorithm").setValueNotifyingHost(1.0f);  // All are heard.
  EXPECT_NEAR(plugin->getTailLengthSeconds(), 4.0, 1e-3);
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
  // Runs `check` on each whose name has `kind` in it, and says how many there are.
  int Each(const juce::String& kind, auto check) {
    int count = 0;
    for (const auto& sound : FactorySounds()) {
      if (!juce::String(sound.name).contains(kind)) continue;
      const ::testing::ScopedTrace trace(__FILE__, __LINE__, sound.name);
      LoadSound(sound.name);
      check();
      ++count;
    }
    return count;
  }

  juce::AudioProcessorGraph host;
  juce::AudioProcessorValueTreeState state{host, nullptr, "Billionaire", CreateParameters()};
  audio::Presets presets{state, FactorySounds(), juce::File("/nonexistent")};
};

TEST_F(SoundsTest, EachSetsRealParametersOnceWithinTheirRange) {
  for (const auto& sound : FactorySounds()) {
    std::set<juce::String> seen;
    for (const auto& [id, value] : sound.settings) {
      const auto* parameter = state.getParameter(id);
      ASSERT_NE(parameter, nullptr) << sound.name << " " << id;
      EXPECT_TRUE(seen.insert(id).second) << sound.name << " " << id;
      const auto& range = parameter->getNormalisableRange();
      EXPECT_GE(value, range.start) << sound.name << " " << id;
      EXPECT_LE(value, range.end) << sound.name << " " << id;
    }
  }
}

// Loud enough to hear and quiet enough to play a chord on, whichever you step to.
TEST_F(SoundsTest, EachPlaysAChordAtASensibleLevel) {
  EXPECT_GE(Each("",
                 [&] {
                   const auto audio = Render(2 * kRate, Chord());
                   for (int side : {0, 1}) {
                     const float peak = audio.getMagnitude(side, 0, audio.getNumSamples());
                     EXPECT_GT(peak, 0.15f) << side;
                     EXPECT_LT(peak, 0.9f) << side;
                   }
                 }),
            15);
}

// So that stepping through them doesn't make you reach for the volume. A bass and the
// rest are each compared with their like, as the ear hears the lows as quieter.
TEST_F(SoundsTest, NeighboursAreAboutAsLoud) {
  const auto differ = [&](bool bass, int note) {
    std::map<float, const char*> levels;  // In dB, at the loudest fifth of a second.
    for (const auto& sound : FactorySounds()) {
      if (juce::String(sound.name).contains("Bass") != bass) continue;
      LoadSound(sound.name);
      const auto audio = Render(2 * kRate, At(0, Note(note)));
      float most = 0.0f;
      for (int at = 0; at < 2 * kRate; at += kRate / 5)
        most = std::max(
            {most, audio.getRMSLevel(0, at, kRate / 5), audio.getRMSLevel(1, at, kRate / 5)});
      levels[20.0f * std::log10(most)] = sound.name;
    }
    const auto [least, quiet] = *levels.begin();
    const auto [most, loud] = *levels.rbegin();
    EXPECT_LT(most - least, bass ? 2.5f : 7.0f) << loud << " over " << quiet;
  };
  differ(true, 29);
  differ(false, 60);
}

// What makes it a piano: a soft strike is not just quieter.
TEST_F(SoundsTest, AHarderStrikeOnThePianoIsBrighter) {
  LoadSound("Electric Piano");
  const auto bright = [&](int velocity) {
    plugin->reset();
    const auto audio = Render(
        kRate / 2, At(0, juce::MidiMessage::noteOn(1, 57, static_cast<juce::uint8>(velocity))));
    const std::vector<float> out(audio.getReadPointer(0), audio.getReadPointer(0) + kRate / 2);
    return audio::testing::Tone(out, 440.0f, kRate) / audio::testing::Tone(out, 220.0f, kRate);
  };
  EXPECT_GT(bright(127), 1.5f * bright(40));
}

TEST_F(SoundsTest, APluckDiesAwayUnderAHeldKey) {
  EXPECT_GE(Each("Pluck",
                 [&] {
                   const auto audio = Render(3 * kRate, Chord());
                   const float all = audio.getMagnitude(0, 3 * kRate);
                   EXPECT_GT(audio.getMagnitude(0, kRate / 20), 0.7f * all);
                   EXPECT_LT(audio.getMagnitude(2 * kRate, kRate), 0.1f * all);
                 }),
            2);
}

// A club plays the lows in mono, and a small speaker leaves them out.
TEST_F(SoundsTest, ABassHasItsFundamentalInTheMiddleAndEnoughAboveIt) {
  EXPECT_GE(Each("Bass",
                 [&] {
                   const auto audio = Render(kRate / 4, At(0, Note(33)));  // 55 Hz.
                   const auto side = [&](int channel) {
                     const float* const from = audio.getReadPointer(channel);
                     return std::vector<float>(from, from + audio.getNumSamples());
                   };
                   const auto left = side(0);
                   const float lowest = audio::testing::Tone(left, 55.0f, kRate);
                   EXPECT_NEAR(audio::testing::Tone(side(1), 55.0f, kRate) / lowest, 1.0f, 0.03f);
                   for (int partial = 2; partial <= 40; ++partial) {
                     const float hz = 55.0f * static_cast<float>(partial);
                     EXPECT_GT(lowest, 0.7f * audio::testing::Tone(left, hz, kRate)) << partial;
                   }
                   // Of all the power, what a small speaker can play.
                   float power = 0.0f;
                   for (float sample : left) power += sample * sample;
                   const float above =
                       power / static_cast<float>(left.size()) - lowest * lowest / 2.0f;
                   EXPECT_GT(above, 0.1f * lowest * lowest / 2.0f);
                 }),
            8);
}

// What makes it neurofunk: it talks, and the floor doesn't notice.
TEST_F(SoundsTest, ABassKeepsMovingOverASubThatHolds) {
  EXPECT_GE(Each("Bass",
                 [&] {
                   const auto audio = Render(6 * kRate, At(0, Note(33)));  // 55 Hz.
                   std::vector<float> subs, brightness;
                   for (int at = kRate / 4; at + 5236 < 6 * kRate; at += 2618) {
                     const float* const from = audio.getReadPointer(0) + at;
                     const std::vector<float> now(from, from + 5236);  // Six cycles.
                     float power = 0.0f, slope = 0.0f;
                     for (size_t i = 1; i < now.size(); ++i) {
                       power += now[i] * now[i];
                       slope += (now[i] - now[i - 1]) * (now[i] - now[i - 1]);
                     }
                     subs.push_back(audio::testing::Tone(now, 55.0f, kRate));
                     brightness.push_back(std::sqrt(slope / power));
                   }
                   const auto spread = [](const std::vector<float>& of) {
                     const auto [low, high] = std::ranges::minmax(of);
                     return high / low;
                   };
                   EXPECT_LT(spread(subs), 1.6f);  // 4 dB.
                   EXPECT_GT(spread(brightness), 1.5f);
                 }),
            8);
}

// Two subs at once beat against each other, and take twice the room.
TEST_F(SoundsTest, ABassPlaysOneNoteAtATime) {
  EXPECT_EQ(Each("Bass",
                 [&] {
                   auto notes = At(0, Note(33));
                   notes.addEvent(Note(40), kRate / 4);
                   const auto audio = Render(kRate, notes);
                   const float* const from = audio.getReadPointer(0) + kRate / 2;
                   const std::vector<float> now(from, from + kRate / 2);
                   EXPECT_LT(audio::testing::Tone(now, 55.0f, kRate),
                             0.05f * audio::testing::Tone(now, 82.407f, kRate));
                 }),
            8);
}

// Its scoop into each note is much of what it is.
TEST_F(SoundsTest, TheScreechLeadGlidesIntoEveryNote) {
  LoadSound("Screech Lead");
  const Patch patch = PatchReader(state).Read();
  EXPECT_EQ(patch.voice_mode, VoiceMode::kMono);
  EXPECT_GT(patch.glide_s, 0.03f);
}

// So that a bar sounds the same on every pass, and in a bounce.
TEST_F(SoundsTest, ABassMovesWithTheNoteOrTheSong) {
  EXPECT_EQ(Each("Bass",
                 [&] {
                   for (const Swing& swing : PatchReader(state).Read().swings)
                     EXPECT_TRUE(swing.sync > 0 || swing.run != LfoRun::kFree);
                 }),
            8);
}

// Or a long note is out of tune with its own sub.
TEST_F(SoundsTest, ABassThatDivesLandsOnItsNote) {
  EXPECT_EQ(Each("Bass",
                 [&] {
                   const Patch patch = PatchReader(state).Read();
                   Synth synth;
                   synth.Prepare(kRate);
                   synth.NoteOn(29, 1.0f);
                   for (int i = 0; i < 3 * kRate / 2; ++i) synth.Next(patch);
                   std::vector<float> out;
                   for (int i = 0; i < kRate; ++i) out.push_back(synth.Next(patch).left);
                   float strongest = 0.0f, most = 0.0f;
                   for (float cents = -300.0f; cents <= 300.0f; cents += 5.0f) {
                     const float hz = 4.0f * 43.6535f * std::exp2(cents / 1200.0f);
                     const float level = audio::testing::Tone(out, hz, kRate);
                     if (level > most) strongest = cents;
                     most = std::max(most, level);
                   }
                   EXPECT_NEAR(strongest, 0.0f, 40.0f);
                 }),
            8);
}

// Records of this kind keep the middle well under the sub, which leaves room for the drums.
TEST_F(SoundsTest, ABasssMiddleStaysUnderItsSub) {
  EXPECT_EQ(Each("Bass",
                 [&] {
                   const auto audio = Render(2 * kRate, At(0, Note(29)));
                   audio::Filter low, high, middle;
                   const auto pass = [](audio::Filter& filter, float in, audio::FilterType type,
                                        float hz) {
                     return filter.Process(in, {type, FilterSlope::k24, hz, 0.0f}, kRate, 1.0f);
                   };
                   float sub = 0.0f, mids = 0.0f;
                   for (int i = 0; i < audio.getNumSamples(); ++i) {
                     const float in = audio.getSample(0, i);
                     const float lows = pass(low, in, audio::FilterType::kLowPass, 90.0f);
                     const float over =
                         pass(middle, pass(high, in, audio::FilterType::kHighPass, 450.0f),
                              audio::FilterType::kLowPass, 1120.0f);
                     sub += lows * lows;
                     mids += over * over;
                   }
                   EXPECT_LT(10.0f * std::log10(mids / sub), -8.0f);
                 }),
            8);
}

// Where one keeps to the song, its own rate is right for 174 BPM, to go back to.
TEST_F(SoundsTest, ASyncedLfoHasARateToGoBackTo) {
  int synced = 0;
  Each("", [&] {
    for (const Swing& swing : PatchReader(state).Read().swings) {
      if (swing.sync == 0) continue;
      const double quarters = audio::kNoteLengths[static_cast<size_t>(swing.sync)].In({});
      EXPECT_NEAR(174.0 / 60.0 / quarters, static_cast<double>(swing.hz), 0.01);
      ++synced;
    }
  });
  EXPECT_GE(synced, 8);
}

// Whatever goes over it, the first operator sounds the key or an octave from it.
TEST_F(ProcessorTest, ARandomSoundHasTheNoteInIt) {
  auto& presets = dynamic_cast<audio::Plugin&>(*plugin).presets();
  const auto& ratio = Parameter("ratio_1");
  for (int seed = 0; seed < 300; ++seed) {
    presets.Randomize(1.0f, seed);
    EXPECT_LE(ratio.convertFrom0to1(ratio.getValue()), 2.0f) << seed;
  }
}

}  // namespace
}  // namespace billionaire
