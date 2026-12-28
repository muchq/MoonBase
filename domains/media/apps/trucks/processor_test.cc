#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <set>
#include <utility>
#include <vector>

#include "domains/media/apps/trucks/factory_sounds.h"
#include "domains/media/apps/trucks/parameters.h"
#include "domains/media/apps/trucks/synth.h"
#include "domains/media/libs/audio/presets/presets.h"
#include "domains/media/libs/audio/testing/plugin_test.h"
#include "domains/media/libs/audio/testing/signal.h"

namespace trucks {
namespace {

using ProcessorTest = audio::testing::PluginTest;
constexpr int kRate = audio::testing::kRate;

class ParametersTest : public ::testing::Test {
 protected:
  const juce::ScopedJuceInitialiser_GUI juce_;
  juce::AudioProcessorGraph host;
  juce::AudioProcessorValueTreeState state{host, nullptr, "Trucks", CreateParameters()};
  const PatchReader reader{state};
};

TEST_F(ParametersTest, EachParameterChangesThePatch) {
  ASSERT_GT(host.getParameters().size(), 100);
  std::vector<Patch> seen{reader.Read()};
  for (auto* parameter : host.getParameters()) {
    const float before = parameter->getValue();
    parameter->setValueNotifyingHost(before);  // Which can round it.
    const Patch rest = reader.Read();
    parameter->setValueNotifyingHost(before > 0.5f ? 0.0f : 1.0f);
    for (const Patch& other : seen) EXPECT_NE(reader.Read(), other) << parameter->getName(64);
    seen.push_back(reader.Read());
    parameter->setValueNotifyingHost(before);
    EXPECT_EQ(reader.Read(), rest) << parameter->getName(64);
  }
}

// Every knob reaches its own part of the engine.
TEST_F(ParametersTest, EachParameterIsWhatItSays) {
  std::vector<std::pair<const char*, std::function<float(const Patch&)>>> all{
      {"noise_grain", [](const Patch& p) { return p.grain_hz; }},
      {"noise_colour", [](const Patch& p) { return p.colour; }},
      {"metal_pitch", [](const Patch& p) { return p.metal_semitones; }},
      {"boom_pitch", [](const Patch& p) { return p.boom_hz; }},
      {"boom_drop", [](const Patch& p) { return p.drop_semitones; }},
      {"boom_drop_time", [](const Patch& p) { return p.drop_s; }},
      {"shell_pitch", [](const Patch& p) { return p.shell_hz; }},
      {"shell_ring", [](const Patch& p) { return p.ring_s; }},
      {"shell_mix", [](const Patch& p) { return p.shell_mix; }},
      {"drive", [](const Patch& p) { return p.drive_db; }},
      {"width", [](const Patch& p) { return p.width; }},
      {"level", [](const Patch& p) { return juce::Decibels::gainToDecibels(p.level); }},
      {"tune", [](const Patch& p) { return p.tune_semitones; }},
      {"key_track", [](const Patch& p) { return p.key_track; }},
      {"rate", [](const Patch& p) { return p.swing.hz; }},
      {"velocity", [](const Patch& p) { return p.velocity; }}};
  const auto contour = [&](const id::Contour& ids, auto of) {
    for (const auto& [id, stage] :
         {std::pair{ids.attack, &Contour::attack_s}, std::pair{ids.hold, &Contour::hold_s},
          std::pair{ids.decay, &Contour::decay_s}, std::pair{ids.curve, &Contour::curve},
          std::pair{ids.hits, &Contour::hits}, std::pair{ids.gap, &Contour::gap_s},
          std::pair{ids.bounce, &Contour::bounce}})
      all.emplace_back(id, [of, stage](const Patch& p) { return of(p).*stage; });
  };
  contour(id::kSpare, [](const Patch& p) { return p.spare; });
  for (size_t i = 0; i < kLayers; ++i) {
    contour(id::kContour[i], [i](const Patch& p) { return p.contours[i]; });
    all.emplace_back(id::kLevels[i], [i](const Patch& p) { return p.levels[i]; });
  }
  for (size_t i = 0; i < kFiltered; ++i) {
    all.emplace_back(id::kFilter[i].cutoff, [i](const Patch& p) { return p.filters[i].cutoff_hz; });
    all.emplace_back(id::kFilter[i].resonance,
                     [i](const Patch& p) { return p.filters[i].resonance; });
  }
  // Each somewhere of its own.
  const auto place = [&](size_t i) {
    return 0.2f + 0.6f * static_cast<float>(i) / static_cast<float>(all.size());
  };
  for (size_t i = 0; i < all.size(); ++i)
    state.getParameter(all[i].first)->setValueNotifyingHost(place(i));
  const Patch patch = reader.Read();
  for (size_t i = 0; i < all.size(); ++i) {
    const auto& [id, value] = all[i];
    EXPECT_NEAR(state.getParameter(id)->convertTo0to1(value(patch)), place(i),
                juce::String(id).endsWith("hits") ? 0.04f : 0.002f)
        << id;
  }
}

// The name of a depth is the only other thing to say which it is.
TEST(RoutesTest, EachMovesTheControlItIsNamedFor) {
  const std::map<juce::String, float Depths::*> depths{
      {"noise_grain", &Depths::grain_octaves},
      {"noise_colour", &Depths::colour},
      {"noise_cutoff", &Depths::noise_cutoff_octaves},
      {"noise_resonance", &Depths::noise_resonance},
      {"noise_level", &Depths::noise_level},
      {"noise_decay", &Depths::noise_decay_octaves},
      {"metal_pitch", &Depths::metal_semitones},
      {"metal_cutoff", &Depths::metal_cutoff_octaves},
      {"metal_resonance", &Depths::metal_resonance},
      {"metal_level", &Depths::metal_level},
      {"metal_decay", &Depths::metal_decay_octaves},
      {"boom_pitch", &Depths::boom_octaves},
      {"boom_drop", &Depths::drop_semitones},
      {"boom_level", &Depths::boom_level},
      {"boom_decay", &Depths::boom_decay_octaves},
      {"shell_pitch", &Depths::shell_octaves},
      {"shell_ring", &Depths::ring_octaves},
      {"shell_mix", &Depths::shell_mix},
      {"drive", &Depths::drive_db},
      {"width", &Depths::width},
      {"level", &Depths::level_db},
      {"tune", &Depths::tune_semitones}};
  EXPECT_EQ(depths.size(), kRoutes.size());
  for (const Route& route : kRoutes) {
    EXPECT_EQ(depths.at(route.id), route.depth) << route.id;
    EXPECT_EQ(juce::String(route.ids[0]), "env_" + juce::String(route.id));
    EXPECT_EQ(juce::String(route.ids[1]), "lfo_" + juce::String(route.id));
    EXPECT_EQ(juce::String(route.ids[2]), "velocity_" + juce::String(route.id));
  }
}

// Within what a knob's position can hold.
TEST_F(ParametersTest, ItStartsAsAPatchDoes) {
  const Patch read = reader.Read(), initial;
  Synth ours, theirs;
  for (Synth* synth : {&ours, &theirs}) {
    synth->Prepare(kRate);
    synth->NoteOn(60, 1.0f);
  }
  EXPECT_GT(Length(initial), 0.0f);
  EXPECT_NEAR(Length(read), Length(initial), 1e-4f);
  float difference = 0.0f, most = 0.0f;
  for (int i = 0; i < kRate / 5; ++i) {
    const float a = ours.Next(read).left, b = theirs.Next(initial).left;
    difference = std::max(difference, std::abs(a - b));
    most = std::max(most, std::abs(b));
  }
  EXPECT_GT(most, 0.05f);
  EXPECT_LT(difference, 0.01f * most);
}

TEST_F(ParametersTest, AsManyGrainsAsThereCanBeIsSolid) {
  auto& grain = *state.getParameter("noise_grain");
  for (const char* text : {"40 Hz", "12.00 kHz", "Solid"}) {
    grain.setValueNotifyingHost(grain.getValueForText(text));
    EXPECT_EQ(grain.getCurrentValueAsText(), text);
  }
  EXPECT_NEAR(reader.Read().grain_hz, kSolid, 1.0f);
}

TEST_F(ParametersTest, HitsAreWhole) {
  auto& hits = *state.getParameter("noise_hits");
  EXPECT_EQ(hits.getCurrentValueAsText(), "1");
  for (int i = 1; i <= kMostHits; ++i) {
    hits.setValueNotifyingHost(hits.getValueForText(juce::String(i)));
    EXPECT_EQ(reader.Read().contours[kNoise].hits, static_cast<float>(i));
    EXPECT_EQ(hits.getCurrentValueAsText(), juce::String(i));
  }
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
      "noise_grain noise_colour noise_type noise_slope noise_cutoff noise_resonance noise_level "
      "noise_attack noise_hold noise_decay noise_curve noise_hits noise_gap noise_bounce "
      "metal_kind metal_pitch metal_type metal_slope metal_cutoff metal_resonance metal_level "
      "metal_attack metal_hold metal_decay metal_curve metal_hits metal_gap metal_bounce "
      "boom_pitch boom_drop boom_drop_time boom_level boom_attack boom_hold boom_decay "
      "boom_curve boom_hits boom_gap boom_bounce shell_material shell_pitch shell_ring "
      "shell_mix drive width level tune key_track choke envelope_attack envelope_hold "
      "envelope_decay envelope_curve envelope_hits envelope_gap envelope_bounce shape sync rate "
      "run velocity env_noise_grain env_noise_colour env_noise_cutoff env_noise_resonance "
      "env_noise_level env_noise_decay env_metal_pitch env_metal_cutoff "
      "env_metal_resonance env_metal_level env_metal_decay env_boom_pitch env_boom_drop "
      "env_boom_level env_boom_decay env_shell_pitch env_shell_ring env_shell_mix "
      "env_drive env_width env_level env_tune lfo_noise_grain lfo_noise_colour "
      "lfo_noise_cutoff lfo_noise_resonance lfo_noise_level lfo_noise_decay "
      "lfo_metal_pitch lfo_metal_cutoff lfo_metal_resonance lfo_metal_level "
      "lfo_metal_decay lfo_boom_pitch lfo_boom_drop lfo_boom_level lfo_boom_decay "
      "lfo_shell_pitch lfo_shell_ring lfo_shell_mix lfo_drive lfo_width lfo_level "
      "lfo_tune velocity_noise_grain velocity_noise_colour velocity_noise_cutoff "
      "velocity_noise_resonance velocity_noise_level velocity_noise_decay "
      "velocity_metal_pitch velocity_metal_cutoff velocity_metal_resonance "
      "velocity_metal_level velocity_metal_decay velocity_boom_pitch velocity_boom_drop "
      "velocity_boom_level velocity_boom_decay velocity_shell_pitch velocity_shell_ring "
      "velocity_shell_mix velocity_drive velocity_width velocity_level velocity_tune");
  EXPECT_EQ(choices.joinIntoString("\n"),
            "noise_type: Low-pass|High-pass|Band-pass|Notch\n"
            "noise_slope: 12 dB/oct|24 dB/oct|48 dB/oct\n"
            "metal_kind: 808|606|Cowbell|Ring\n"
            "metal_type: Low-pass|High-pass|Band-pass|Notch\n"
            "metal_slope: 12 dB/oct|24 dB/oct|48 dB/oct\n"
            "shell_material: Drum|Plate|Bar|Can\n"
            "choke: Off|On\n"
            "shape: Triangle|Square|Saw Up|Saw Down|S & H|Smooth|Perlin|Walk|Coin Flip\n"
            "sync: Off|4 bars|2 bars|1 bar|1/2 dotted|1/2|1/2 triplet|1/4 dotted|1/4|1/4 "
            "triplet|1/8 dotted|1/8|1/8 triplet|1/16 dotted|1/16|1/16 triplet|1/32 "
            "dotted|1/32|1/32 triplet\n"
            "run: Free|Note|Once");
}

TEST_F(ProcessorTest, TheTailIsTheLongestLayerThatIsHeardAndTheShellAfterIt) {
  const auto set = [&](const char* id, float value) {
    Parameter(id).setValueNotifyingHost(Parameter(id).convertTo0to1(value));
  };
  set("noise_decay", 0.5f);
  set("boom_decay", 4.0f);
  set("boom_level", 0.0f);
  EXPECT_NEAR(plugin->getTailLengthSeconds(), 0.5, 1e-3);
  set("boom_level", 0.5f);
  EXPECT_NEAR(plugin->getTailLengthSeconds(), 4.0, 1e-3);
  set("shell_mix", 0.5f);
  set("shell_ring", 2.0f);
  // And a boom can build up in it.
  EXPECT_GE(plugin->getTailLengthSeconds(), 6.0);
  EXPECT_LE(plugin->getTailLengthSeconds(), 8.0);
}

// It goes on as it was struck, whatever the knobs say by then.
TEST_F(ProcessorTest, AHitThatIsPlayingKeepsItsTail) {
  const auto set = [&](const char* id, float value) {
    Parameter(id).setValueNotifyingHost(Parameter(id).convertTo0to1(value));
  };
  set("noise_level", 0.0f);
  set("metal_level", 0.0f);
  set("boom_level", 1.0f);
  set("boom_curve", 0.0f);
  set("boom_decay", 3.0f);
  set("level", 0.0f);
  Render(kRate / 10, At(0, Note()));
  set("boom_decay", 0.002f);
  Render(kRate / 10);
  EXPECT_NEAR(plugin->getTailLengthSeconds(), 2.8, 0.01);
  Render(kRate);
  const double tail = plugin->getTailLengthSeconds();
  EXPECT_NEAR(tail, 1.8, 0.01);
  EXPECT_GT(Render(juce::roundToInt(tail * kRate)).getMagnitude(0, kRate), 0.2f);
  EXPECT_LT(Render(kRate / 10).getMagnitude(0, kRate / 10), 1e-3f);
  EXPECT_LT(plugin->getTailLengthSeconds(), 0.01);
  // Nor has one that is cut off any.
  set("boom_decay", 3.0f);
  Render(kRate / 10, At(0, Note()));
  set("boom_decay", 0.002f);
  plugin->reset();
  EXPECT_LT(plugin->getTailLengthSeconds(), 0.01);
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
  void Each(auto check) {
    ASSERT_GE(FactorySounds().size(), 20u);
    for (const auto& sound : FactorySounds()) {
      const ::testing::ScopedTrace trace(__FILE__, __LINE__, sound.name);
      LoadSound(sound.name);
      check();
    }
  }
  std::vector<float> Hit(const juce::String& name, float seconds, int velocity = 127) {
    LoadSound(name);
    const auto audio =
        Render(juce::roundToInt(seconds * kRate),
               At(0, juce::MidiMessage::noteOn(1, 60, static_cast<juce::uint8>(velocity))));
    return {audio.getReadPointer(0), audio.getReadPointer(0) + audio.getNumSamples()};
  }
  static std::vector<float> Part(const std::vector<float>& of, float from, float to) {
    return {of.begin() + juce::roundToInt(from * kRate), of.begin() + juce::roundToInt(to * kRate)};
  }
  static float Rms(const std::vector<float>& of) {
    float power = 0.0f;
    for (float sample : of) power += sample * sample;
    return std::sqrt(power / static_cast<float>(of.size()));
  }
  // How fast it moves for how loud it is.
  static float Brightness(const std::vector<float>& of) {
    std::vector<float> steps;
    for (size_t i = 1; i < of.size(); ++i) steps.push_back(of[i] - of[i - 1]);
    return Rms(steps) / Rms(of);
  }

  juce::AudioProcessorGraph host;
  juce::AudioProcessorValueTreeState state{host, nullptr, "Trucks", CreateParameters()};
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

TEST_F(SoundsTest, TheFirstIsHowItStarts) {
  ASSERT_FALSE(FactorySounds().empty());
  EXPECT_TRUE(FactorySounds().front().settings.empty());
}

// So that stepping through them doesn't make you reach for the volume.
TEST_F(SoundsTest, EachIsAboutAsLoudAsTheRest) {
  std::map<float, const char*> peaks;
  for (const auto& sound : FactorySounds())
    peaks[audio::testing::Peak(Hit(sound.name, 2.0f))] = sound.name;
  ASSERT_GE(peaks.size(), 20u);
  EXPECT_GT(peaks.begin()->first, 0.25f) << peaks.begin()->second;
  EXPECT_LT(peaks.rbegin()->first, 0.7f) << peaks.rbegin()->second;
}

// It goes by the tail when it stops playing the plug-in.
TEST_F(SoundsTest, EachIsOverByTheTail) {
  Each([&] {
    const double tail = plugin->getTailLengthSeconds();
    Render(juce::roundToInt(tail * kRate) + kRate / 10, At(0, Note()));
    EXPECT_LT(Render(kRate / 10).getMagnitude(0, kRate / 10), 0.01f) << tail;
  });
}

TEST_F(SoundsTest, ASoftHitIsSofter) {
  Each([&] {
    const auto name = presets.current().name;
    EXPECT_LT(audio::testing::Peak(Hit(name, 1.0f, 30)),
              0.8f * audio::testing::Peak(Hit(name, 1.0f)));
  });
}

// As a real one does, and the machines can't.
TEST_F(SoundsTest, TheCrashOpensUpAfterItIsStruck) {
  const auto out = Hit("Crash", 2.0f);
  const float struck = Brightness(Part(out, 0.0f, 0.02f));
  const float open = Brightness(Part(out, 0.1f, 0.15f));
  EXPECT_GT(open, 1.3f * struck);
  EXPECT_LT(Brightness(Part(out, 1.5f, 1.7f)), 0.8f * open);
}

// 540 and 800 Hz, as the machine's.
TEST_F(SoundsTest, TheCowbellIsAFifthApart) {
  const auto out = Part(Hit("808 Cowbell", 0.3f), 0.0f, 0.2f);
  const float between = audio::testing::Tone(out, 670.0f, kRate);
  EXPECT_GT(audio::testing::Tone(out, 540.0f, kRate), 5.0f * between);
  EXPECT_GT(audio::testing::Tone(out, 800.0f, kRate), 5.0f * between);
  // Not all six.
  EXPECT_LT(audio::testing::Tone(out, 522.7f, kRate),
            0.3f * audio::testing::Tone(out, 540.0f, kRate));
  EXPECT_LT(audio::testing::Tone(out, 369.6f, kRate),
            0.1f * audio::testing::Tone(out, 540.0f, kRate));
}

TEST_F(SoundsTest, TheOpenHatClosesWithTheKey) {
  LoadSound("808 Open Hat");
  Render(kRate / 20, At(0, Note()));
  EXPECT_GT(Render(kRate / 20).getMagnitude(0, kRate / 20), 0.02f);
  Render(kRate / 20, At(0, juce::MidiMessage::noteOff(1, 60)));
  EXPECT_EQ(Render(kRate / 20).getMagnitude(0, kRate / 20), 0.0f);
}

TEST_F(SoundsTest, TheBoomsShakeTheFloor) {
  for (const char* name : {"808 Boom", "Thunder", "Drop In"}) {
    const auto out = Hit(name, 1.0f);
    audio::Filter low;
    std::vector<float> lows;
    for (float sample : out)
      lows.push_back(
          low.Process(sample, {audio::FilterType::kLowPass, audio::FilterSlope::k24, 120.0f, 0.0f},
                      kRate, 1.0f));
    EXPECT_GT(Rms(lows), 0.7f * Rms(out)) << name;
  }
}

// Where a drum machine's notes are, for the ones that keep to their pitch.
TEST_F(SoundsTest, TheSnaresAndHatsAreTheSameOnAnyKey) {
  Each([&] {
    const auto name = presets.current().name;
    if (!name.contains("Snare") && !name.contains("Hat")) return;
    EXPECT_EQ(PatchReader(state).Read().key_track, 0.0f);
  });
}

TEST_F(SoundsTest, WhatTracksTheKeyIsInTune) {
  Each([&] {
    const Patch patch = PatchReader(state).Read();
    const auto name = presets.current().name;
    if (patch.key_track == 0.0f || name.contains("Cowbell") || name.contains("Ride")) return;
    const float hz = patch.levels[kBoom] > 0.0f ? patch.boom_hz : patch.shell_hz;
    const float octaves = std::log2(hz * std::exp2(patch.tune_semitones / 12.0f) / 261.63f);
    EXPECT_NEAR(octaves, std::round(octaves), 0.01f) << hz;
  });
}

// Closer and softer each time, as it comes to rest.
TEST_F(SoundsTest, TheDroppedBoardBounces) {
  const auto out = Hit("Dropped Board", 2.0f);
  const Contour contour = PatchReader(state).Read().contours[kNoise];
  ASSERT_GE(contour.hits, 4.0f);
  float gap = 1.0f, loud = 1.0f;
  for (int hit = 0; hit < 3; ++hit) {
    const float at = StartOf(contour, hit), next = StartOf(contour, hit + 1);
    EXPECT_LT(next - at, gap);
    gap = next - at;
    const float peak = audio::testing::Peak(Part(out, at, at + 0.01f));
    EXPECT_LT(peak, 0.95f * loud) << hit;
    EXPECT_GT(peak, 1.5f * audio::testing::Peak(Part(out, next - 0.005f, next))) << hit;
    loud = peak;
  }
}

}  // namespace
}  // namespace trucks
