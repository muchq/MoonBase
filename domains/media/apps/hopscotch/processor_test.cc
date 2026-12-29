#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <tuple>
#include <vector>

#include "domains/media/apps/hopscotch/parameters.h"
#include "domains/media/libs/audio/dsp/delay.h"
#include "domains/media/libs/audio/plugin/effect.h"
#include "domains/media/libs/audio/testing/play_head.h"
#include "domains/media/libs/audio/testing/plugin_test.h"

namespace hopscotch {
namespace {

constexpr int kRate = audio::testing::kRate;

// Only the parameters, where a test can read them as the sound does.
class Bare final : public audio::Effect {
 public:
  Bare() : Effect("Bare", CreateParameters(), FactorySounds()) {}
  using Effect::state;
  double getTailLengthSeconds() const override { return 0.0; }
  juce::AudioProcessorEditor* createEditor() override { return nullptr; }

 private:
  int Prepare(float) override { return 0; }
  void Silence() override {}
  void Process(const audio::Block&) override {}
};

// Through the plug-in as a host has it.
class ProcessorTest : public audio::testing::PluginTest {
 protected:
  ProcessorTest() { plugin->setPlayHead(&host); }

  void Set(const char* id, float value) {
    auto& parameter = Parameter(id);
    parameter.setValueNotifyingHost(parameter.convertTo0to1(value));
  }
  void SetNote(const juce::String& name) {
    const auto& choices = dynamic_cast<juce::AudioParameterChoice&>(Parameter(id::kNote)).choices;
    ASSERT_TRUE(choices.contains(name)) << name;
    Set(id::kNote, static_cast<float>(choices.indexOf(name)));
  }

  // In blocks of 512, alike on both sides. Returns the left.
  std::vector<float> Play(const std::vector<float>& in) {
    std::vector<float> out;
    juce::MidiBuffer midi;
    for (size_t at = 0; at < in.size(); at += 512) {
      const auto samples = static_cast<int>(std::min<size_t>(512, in.size() - at));
      juce::AudioBuffer<float> audio(2, samples);
      for (int c = 0; c < 2; ++c) audio.copyFrom(c, 0, in.data() + at, samples);
      plugin->processBlock(audio, midi);
      out.insert(out.end(), audio.getReadPointer(0), audio.getReadPointer(0) + samples);
    }
    return out;
  }
  // Where the repeats of a click land.
  std::vector<size_t> Lands(size_t samples) {
    std::vector<float> click(samples);
    click[0] = 1.0f;
    const auto out = Play(click);
    std::vector<size_t> at;
    for (size_t i = 1; i < out.size(); ++i)
      if (std::abs(out[i]) > 1e-3f) at.push_back(i);
    return at;
  }

  audio::testing::PlayHead host;
  int played_ = 0;
};

TEST_F(ProcessorTest, RepeatsLandOnTheirSampleAtTheSongsTempo) {
  using Samples = std::vector<size_t>;
  Set(id::kFeedback, 0.5f);
  for (const auto& [bpm, note, apart] : {std::tuple(120.0, "1/8 dotted", 18000u),
                                         {100.0, "1/4", 28800u},
                                         {93.0, "1/16", 7742u},
                                         {90.0, "1/8 triplet", 10667u}}) {
    SetNote(note);
    host.Play(bpm, 0.0);
    plugin->reset();
    EXPECT_EQ(Lands(3 * apart + 1), (Samples{apart, 2 * apart, 3 * apart})) << note;
  }
  SetNote("Off");
  Set(id::kTime, 0.25f);
  plugin->reset();
  EXPECT_EQ(Lands(24001), (Samples{12000, 24000}));
}

TEST_F(ProcessorTest, ABarIsAsLongAsTheSongsBars) {
  SetNote("1 bar");
  host.Play(120.0, 0.0);
  host.now->setTimeSignature(juce::AudioPlayHead::TimeSignature{3, 4});
  EXPECT_EQ(Lands(80000), std::vector<size_t>{72000});
}

TEST_F(ProcessorTest, ATempoChangeWhilePlayingSlidesWithoutAClick) {
  SetNote("1/4");
  Set(id::kMix, 1.0f);
  const auto tone = [&](size_t samples) {
    std::vector<float> sound(samples);
    for (float& s : sound)
      s = 0.4f * static_cast<float>(
                     std::sin(juce::MathConstants<double>::twoPi * 200.0 * played_++ / kRate));
    return sound;
  };
  Set(id::kFeedback, 0.0f);
  host.Play(120.0, 0.0);
  float last = Play(tone(2 * kRate)).back();
  const float step = 0.4f * 200.0f * juce::MathConstants<float>::twoPi / kRate;
  for (double bpm : {180.0, 60.0, 61.0}) {
    host.Play(bpm, 4.0);
    for (float s : Play(tone(3 * kRate))) {
      ASSERT_LE(std::abs(s - last), 2.05f * step) << bpm;
      last = s;
    }
  }
  Play(std::vector<float>(5 * kRate));
  EXPECT_EQ(Lands(47214), std::vector<size_t>{47213}) << "It ends up in time";
}

TEST_F(ProcessorTest, TheHostIsToldHowLongTheTailIs) {
  SetNote("1/4");
  Set(id::kFeedback, 0.5f);
  host.Play(120.0, 0.0);
  Render(512);
  EXPECT_NEAR(plugin->getTailLengthSeconds(), 7.0, 1e-3);
  host.Play(60.0, 0.0);
  Render(512);
  EXPECT_NEAR(plugin->getTailLengthSeconds(), 14.0, 1e-3);
  // Hosts ask from any thread, and may not have played anything since.
  SetNote("Off");
  Set(id::kTime, 0.1f);
  Set(id::kFeedback, 0.0f);
  EXPECT_NEAR(plugin->getTailLengthSeconds(), 0.1, 1e-3);
  Set(id::kFeedback, 1.0f);
  EXPECT_EQ(plugin->getTailLengthSeconds(), std::numeric_limits<double>::infinity());
}

// Hosts say the tempo only in a block, and some ask for the tail before one.
TEST_F(ProcessorTest, BeforeTheTempoIsKnownTheTailHasRoomForAny) {
  SetNote("1/4");
  Set(id::kFeedback, 0.5f);
  host.Play(60.0, 0.0);
  EXPECT_NEAR(plugin->getTailLengthSeconds(), 14.0 * audio::Delay::kLongest, 1e-3);
  Render(512);
  EXPECT_NEAR(plugin->getTailLengthSeconds(), 14.0, 1e-3);
}

// The tempo may have changed since, and some hosts ask only here.
TEST_F(ProcessorTest, StartingAgainForgetsTheTempo) {
  SetNote("1/4");
  Set(id::kFeedback, 0.5f);
  host.Play(120.0, 0.0);
  Render(512);
  EXPECT_NEAR(plugin->getTailLengthSeconds(), 7.0, 1e-3);
  host.Play(60.0, 0.0);
  plugin->releaseResources();
  plugin->prepareToPlay(kRate, 512);
  EXPECT_NEAR(plugin->getTailLengthSeconds(), 14.0 * audio::Delay::kLongest, 1e-3);
  Render(512);
  EXPECT_NEAR(plugin->getTailLengthSeconds(), 14.0, 1e-3);
}

TEST_F(ProcessorTest, WithoutSyncTheTailNeedsNoTempo) {
  SetNote("Off");
  Set(id::kTime, 0.1f);
  Set(id::kFeedback, 0.0f);
  EXPECT_NEAR(plugin->getTailLengthSeconds(), 0.1, 1e-3);
}

TEST_F(ProcessorTest, NothingComesOutLate) { EXPECT_EQ(plugin->getLatencySamples(), 0); }

TEST_F(ProcessorTest, EachKnobSetsWhatItSays) {
  Bare bare;
  auto& state = bare.state();
  const SettingsReader reader(state);
  const auto set = [&](const char* id, float value) {
    auto& parameter = *state.getParameter(id);
    parameter.setValueNotifyingHost(parameter.convertTo0to1(value));
  };
  const audio::Song song{.bpm = 120.0, .bar = 4.0, .position = {}};
  EXPECT_FLOAT_EQ(reader.Read(song).time_s, 0.375f);
  EXPECT_TRUE(reader.synced());
  EXPECT_EQ(reader.Read(song).low_cut_hz, 0.0f) << "Off";
  EXPECT_EQ(reader.Read(song).high_cut_hz, 0.0f) << "Off";
  EXPECT_FALSE(reader.Read(song).ping_pong);
  set(id::kNote, 0.0f);
  set(id::kTime, 0.7f);
  set(id::kFeedback, 0.6f);
  set(id::kLowCut, 150.0f);
  set(id::kHighCut, 3000.0f);
  set(id::kPingPong, 1.0f);
  set(id::kMix, 0.2f);
  EXPECT_FALSE(reader.synced());
  const auto now = reader.Read(song);
  EXPECT_NEAR(now.time_s, 0.7f, 1e-3f);
  EXPECT_NEAR(now.feedback, 0.6f, 1e-3f);
  EXPECT_NEAR(now.low_cut_hz, 150.0f, 0.01f);
  EXPECT_NEAR(now.high_cut_hz, 3000.0f, 0.5f);
  EXPECT_TRUE(now.ping_pong);
  EXPECT_NEAR(now.mix, 0.2f, 1e-3f);
}

// Projects store the place in the list.
TEST_F(ProcessorTest, SyncKeepsItsOrder) {
  const auto& choices = dynamic_cast<juce::AudioParameterChoice&>(Parameter(id::kNote)).choices;
  EXPECT_EQ(choices.joinIntoString(", ").toStdString(),
            "Off, 1 bar, 1/2 dotted, 1/2, 1/2 triplet, 1/4 dotted, 1/4, 1/4 triplet, 1/8 dotted, "
            "1/8, 1/8 triplet, 1/16 dotted, 1/16, 1/16 triplet, 1/32 dotted, 1/32, 1/32 triplet");
}

TEST_F(ProcessorTest, ReadingsKeepWhatMatters) {
  const auto reads = [&](const char* id, float value) {
    Set(id, value);
    return Parameter(id).getCurrentValueAsText();
  };
  EXPECT_EQ(reads(id::kTime, 0.0014f), "1.4 ms");
  EXPECT_EQ(reads(id::kTime, 0.25f), "250 ms");
  EXPECT_EQ(reads(id::kTime, 4.0f), "4.00 s");
  EXPECT_EQ(reads(id::kLowCut, 20.0f), "Off");
  EXPECT_EQ(reads(id::kLowCut, 120.0f), "120 Hz");
  EXPECT_EQ(reads(id::kHighCut, 20000.0f), "Off");
  EXPECT_EQ(reads(id::kHighCut, 5000.0f), "5.00 kHz");
  EXPECT_EQ(reads(id::kFeedback, 0.4f), "40%");
}

// So that stepping through them compares how they sound, and not how loud they are.
TEST_F(ProcessorTest, PresetsComeOutAboutAsLoudAsTheTrack) {
  for (const auto& sound : FactorySounds()) {
    plugin.reset(createPluginFilter());
    plugin->prepareToPlay(kRate, 512);
    for (const auto& [id, value] : sound.settings) Set(id, value);
    juce::Random random(1);
    std::vector<float> noise(8 * kRate);
    for (float& s : noise) s = 0.3f * (2.0f * random.nextFloat() - 1.0f);
    const auto out = Play(noise);
    const auto loudness = [](const std::vector<float>& from) {
      double sum = 0.0;
      for (size_t i = from.size() / 2; i < from.size(); ++i) sum += from[i] * from[i];
      return 10.0 * std::log10(sum);
    };
    EXPECT_NEAR(loudness(out), loudness(noise), 6.0) << sound.name;
  }
}

}  // namespace
}  // namespace hopscotch
