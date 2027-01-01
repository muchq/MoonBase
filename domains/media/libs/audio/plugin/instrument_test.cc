#include "domains/media/libs/audio/plugin/instrument.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <initializer_list>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <vector>

#include "domains/media/libs/audio/plugin/depths.h"
#include "domains/media/libs/audio/plugin/parameters.h"
#include "domains/media/libs/audio/routing/routing.h"
#include "domains/media/libs/audio/testing/play_head.h"

namespace audio {
namespace {

// A made-up synth whose sound is a number you can read: the level its keys ask
// for, and how it was played.
struct Reach {
  float level = 0.0f;
};
struct Sound {
  float level = 0.5f;
  Reach key;
};
constexpr std::array kSources{Source<Sound, Reach>{"Key", &Sound::key, 0}};
constexpr std::array<Route<Reach, 1>, 1> kRoutes{
    {{"level", "Level", &Reach::level, 1.0f, {"key_level"}, {0.5f}, 2}}};
const std::vector<FactorySound> kFactory{{"Plain", {}}, {"Quiet", {{"level", 0.125f}}}};

class Toy : public Instrument {
 public:
  explicit Toy(const juce::StringArray& more_outputs = {})
      : Instrument("Toy", Controls(), kFactory, {}, more_outputs) {}

  double getTailLengthSeconds() const override { return 0.0; }
  juce::AudioProcessorEditor* createEditor() override { return nullptr; }
  using Instrument::presets;
  using Instrument::song;
  using Instrument::state;

  float sample_rate = 0.0f;
  std::string played;
  int blocks = 0;

 protected:
  bool held() const { return held_; }

 private:
  static juce::AudioProcessorValueTreeState::ParameterLayout Controls() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add(Float("level", "Level", {0.0f, 1.0f, 0.5f}, 0.5f, kPercent));
    AddDepths<kSources, kRoutes>(layout, Sound{},
                                 [](const auto&) -> const Unit& { return kShare; });
    return layout;
  }

  void Prepare(float rate) override { sample_rate = rate; }
  void Silence() override { Play("silence"), held_ = false; }
  void StartBlock() override {
    ++blocks;
    sound_.level = level_->load();
    depths_.Read(sound_);
  }
  void Render(float* out, int samples) override {
    for (int i = 0; i < samples; ++i) out[i] = held_ ? sound_.level + sound_.key.level : 0.0f;
  }
  void NoteOn(int note, float velocity) override {
    Play("on " + std::to_string(note) + " " + juce::String(velocity, 2).toStdString());
    held_ = true;
  }
  void NoteOff(int note) override { Play("off " + std::to_string(note)), held_ = false; }
  void ReleaseAll() override { Play("release"), held_ = false; }
  void Bend(float semitones) override { Play("bend " + juce::String(semitones, 2).toStdString()); }
  void Wheel(float amount) override { Play("wheel " + juce::String(amount, 2).toStdString()); }
  void Play(const std::string& what) { played += (played.empty() ? "" : ", ") + what; }

  const std::atomic<float>* const level_ = state().getRawParameterValue("level");
  const DepthReader<kSources, kRoutes> depths_{state()};
  Sound sound_;
  bool held_ = false;
};

class InstrumentTest : public ::testing::Test {
 protected:
  juce::AudioBuffer<float> Render(int samples, juce::MidiBuffer midi = {}, int channels = 2) {
    juce::AudioBuffer<float> audio(channels, samples);
    for (int c = 0; c < channels; ++c)  // Hosts reuse buffers.
      juce::FloatVectorOperations::fill(audio.getWritePointer(c), 9.0f, samples);
    toy.processBlock(audio, midi);
    return audio;
  }

  juce::ScopedJuceInitialiser_GUI juce_;
  Toy toy;
};

class WideToy final : public Toy {
  void RenderStereo(float* left, float* right, int samples) override {
    std::fill_n(left, samples, 0.25f);
    std::fill_n(right, samples, -0.25f);
  }
};

TEST(StereoTest, ASynthCanGiveEachSideItsOwn) {
  const juce::ScopedJuceInitialiser_GUI juce;
  WideToy toy;
  juce::AudioBuffer<float> audio(2, 64);
  juce::MidiBuffer midi;
  midi.addEvent(juce::MidiMessage::noteOn(1, 60, juce::uint8{100}), 20);
  toy.processBlock(audio, midi);
  for (int i = 0; i < 64; ++i) {
    ASSERT_EQ(audio.getSample(0, i), 0.25f);
    ASSERT_EQ(audio.getSample(1, i), -0.25f);
  }
}

TEST_F(InstrumentTest, NotesLandOnTheirSampleInEveryChannel) {
  juce::MidiBuffer midi;
  midi.addEvent(juce::MidiMessage::noteOn(1, 60, juce::uint8{127}), 100);
  midi.addEvent(juce::MidiMessage::noteOff(1, 60), 300);
  const auto audio = Render(512, midi);
  for (int channel = 0; channel < 2; ++channel)
    for (int i = 0; i < 512; ++i)
      ASSERT_EQ(audio.getSample(channel, i), i >= 100 && i < 300 ? 0.5f : 0.0f) << i;
  EXPECT_EQ(toy.blocks, 1);  // The parameters are read once.
}

TEST_F(InstrumentTest, EveryMessageReachesTheSynth) {
  toy.played.clear();
  juce::MidiBuffer midi;
  midi.addEvent(juce::MidiMessage::noteOn(1, 60, juce::uint8{127}), 0);
  midi.addEvent(juce::MidiMessage::noteOn(1, 60, juce::uint8{0}), 1);
  midi.addEvent(juce::MidiMessage::pitchWheel(1, 0), 2);
  midi.addEvent(juce::MidiMessage::pitchWheel(1, 8192), 3);
  midi.addEvent(juce::MidiMessage::allNotesOff(1), 4);
  midi.addEvent(juce::MidiMessage::allSoundOff(1), 5);
  Render(16, midi);
  EXPECT_EQ(toy.played, "on 60 1.00, off 60, bend -2.00, bend 0.00, release, silence");
  toy.played.clear();
  toy.reset();
  EXPECT_EQ(toy.played, "silence");
}

TEST_F(InstrumentTest, TheModWheelReachesTheSynth) {
  toy.played.clear();
  juce::MidiBuffer midi;
  midi.addEvent(juce::MidiMessage::controllerEvent(1, 1, 127), 0);
  midi.addEvent(juce::MidiMessage::controllerEvent(1, 7, 127), 1);  // Another control.
  midi.addEvent(juce::MidiMessage::controllerEvent(1, 1, 0), 2);
  Render(16, midi);
  EXPECT_EQ(toy.played, "wheel 1.00, wheel 0.00");
}

TEST_F(InstrumentTest, AResetPutsBothWheelsBack) {
  toy.played.clear();
  juce::MidiBuffer midi;
  midi.addEvent(juce::MidiMessage::controllerEvent(1, 121, 0), 0);
  Render(16, midi);
  EXPECT_EQ(toy.played, "bend 0.00, wheel 0.00");
}

class PedalTest : public InstrumentTest {
 protected:
  static juce::MidiMessage On(int note) {
    return juce::MidiMessage::noteOn(1, note, juce::uint8{127});
  }
  static juce::MidiMessage Off(int note) { return juce::MidiMessage::noteOff(1, note); }
  static juce::MidiMessage Pedal(int value) {
    return juce::MidiMessage::controllerEvent(1, 64, value);
  }
  std::string Play(std::initializer_list<juce::MidiMessage> messages) {
    juce::MidiBuffer midi;
    int at = 0;
    for (const auto& message : messages) midi.addEvent(message, at++);
    toy.played.clear();
    Render(16, midi);
    return toy.played;
  }
};

TEST_F(PedalTest, HoldsKeysReleasedWhileItIsDown) {
  EXPECT_EQ(Play({On(60), Pedal(127), Off(60)}), "on 60 1.00");
  EXPECT_EQ(Play({}), "");
  EXPECT_EQ(Play({Pedal(0)}), "off 60");
  EXPECT_EQ(Play({Pedal(0)}), "");
  EXPECT_EQ(Play({On(60), Off(60)}), "on 60 1.00, off 60");
}

TEST_F(PedalTest, IsDownFromHalfway) {
  EXPECT_EQ(Play({Pedal(63), On(60), Off(60)}), "on 60 1.00, off 60");
  EXPECT_EQ(Play({Pedal(64), On(60), Off(60)}), "on 60 1.00");
  EXPECT_EQ(Play({Pedal(63)}), "off 60");
}

TEST_F(PedalTest, LeavesAKeyThatIsStillDown) {
  EXPECT_EQ(Play({Pedal(127), On(60), On(64), Off(64), Pedal(0)}),
            "on 60 1.00, on 64 1.00, off 64");
  EXPECT_EQ(Play({Off(60)}), "off 60");
}

// Or a synth with one voice would go back to an older one as they end.
TEST_F(PedalTest, LetsGoOfTheNewestLast) {
  Play({Pedal(127), On(62), Off(62), On(64), Off(64), On(60), Off(60)});
  EXPECT_EQ(Play({Pedal(0)}), "off 62, off 64, off 60");
  Play({Pedal(127), On(62), On(60), Off(60), Off(62)});
  EXPECT_EQ(Play({Pedal(0)}), "off 62, off 60");
}

TEST_F(PedalTest, AKeyStruckAgainIsANewNote) {
  EXPECT_EQ(Play({Pedal(127), On(60), Off(60), On(60)}), "on 60 1.00, off 60, on 60 1.00");
  EXPECT_EQ(Play({Pedal(0)}), "");  // It is down.
  EXPECT_EQ(Play({Off(60)}), "off 60");
}

TEST_F(PedalTest, IsLiftedByAResetOfTheControllers) {
  Play({Pedal(127), On(60), Off(60)});
  EXPECT_EQ(Play({juce::MidiMessage::allControllersOff(1)}), "bend 0.00, wheel 0.00, off 60");
  EXPECT_EQ(Play({On(60), Off(60)}), "on 60 1.00, off 60");
}

TEST_F(PedalTest, HoldsNothingOnceEverythingIsOff) {
  for (const auto& off : {juce::MidiMessage::allNotesOff(1), juce::MidiMessage::allSoundOff(1)}) {
    Play({Pedal(127), On(60), Off(60), off});
    EXPECT_EQ(Play({Pedal(0)}), "");
  }
}

// A host that stops with it down may never say that it came up.
TEST_F(PedalTest, AHostsResetLiftsIt) {
  Play({Pedal(127), On(60), Off(60)});
  toy.reset();
  EXPECT_EQ(Play({On(64), Off(64)}), "on 64 1.00, off 64");
  Play({Pedal(127), On(60), Off(60)});
  toy.prepareToPlay(48000.0, 512);
  EXPECT_EQ(Play({On(64), Off(64)}), "on 64 1.00, off 64");
}

TEST_F(InstrumentTest, ALateMessageOrNoChannelsIsSafe) {
  juce::MidiBuffer midi;
  midi.addEvent(juce::MidiMessage::noteOn(1, 60, juce::uint8{127}), 900);
  std::vector<float> memory(1024, 9.0f);
  float* channels[] = {memory.data()};
  juce::AudioBuffer<float> audio(channels, 1, 512);
  toy.processBlock(audio, midi);
  EXPECT_EQ(memory[511], 0.0f);
  EXPECT_EQ(memory[512], 9.0f);                  // Not ours to write to.
  EXPECT_EQ(Render(512).getSample(0, 0), 0.5f);  // It is still played.
  Render(512, midi, 0);
}

TEST_F(InstrumentTest, ABypassIsSilentAndPlaysOn) {
  juce::AudioBuffer<float> audio(2, 64);
  juce::MidiBuffer midi;
  midi.addEvent(juce::MidiMessage::noteOn(1, 60, juce::uint8{127}), 0);
  toy.processBlockBypassed(audio, midi);
  EXPECT_EQ(audio.getMagnitude(0, 64), 0.0f);
  EXPECT_EQ(Render(64).getSample(0, 0), 0.5f);
}

TEST_F(InstrumentTest, DepthsAreParametersThatReachTheSound) {
  const auto* const depth = toy.state().getParameter("key_level");
  ASSERT_NE(depth, nullptr);
  EXPECT_EQ(depth->getName(64), "Key to Level");
  EXPECT_EQ(depth->getCurrentValueAsText(), "0%");
  EXPECT_EQ(depth->getVersionHint(), 2);
  EXPECT_NEAR(depth->convertFrom0to1(0.75f), 0.25f, 1e-4f);  // Automation is stored on this curve.
  toy.state().getParameter("key_level")->setValueNotifyingHost(depth->convertTo0to1(0.25f));
  juce::MidiBuffer midi;
  midi.addEvent(juce::MidiMessage::noteOn(1, 60, juce::uint8{127}), 0);
  EXPECT_NEAR(Render(64, midi).getSample(0, 0), 0.75f, 1e-4f);
}

TEST_F(InstrumentTest, TheProjectKeepsTheSoundAndItsPreset) {
  ASSERT_TRUE(toy.presets().Load({"Quiet", true}));
  juce::MemoryBlock saved;
  toy.getStateInformation(saved);
  Toy other;
  other.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
  EXPECT_NEAR(other.state().getRawParameterValue("level")->load(), 0.125f, 1e-4f);
  EXPECT_EQ(other.presets().current(), (Preset{"Quiet", true}));
  other.setStateInformation("not a project", 13);
  EXPECT_EQ(other.presets().current(), (Preset{"Quiet", true}));
}

// For the thread sanitizer: a host asks from any thread.
TEST_F(InstrumentTest, TheNameCanBeReadWhileAPresetLoads) {
  std::atomic<bool> done{false};
  std::thread host([&] {
    while (!done) EXPECT_EQ(toy.getName(), "Toy");
  });
  for (int i = 0; i < 200; ++i) toy.presets().Load({i % 2 == 0 ? "Quiet" : "Plain", true});
  done = true;
  host.join();
}

TEST_F(InstrumentTest, TheSongIsWhereTheHostSays) {
  testing::PlayHead host;
  toy.setPlayHead(&host);
  host.Play(174.0, 9.5);
  host.now->setTimeSignature(juce::AudioPlayHead::TimeSignature{6, 8});
  Render(64);
  EXPECT_EQ(toy.song().bpm, 174.0);
  EXPECT_EQ(toy.song().bar, 3.0);
  EXPECT_EQ(toy.song().position, 9.5);
  host.now->setIsPlaying(false);
  Render(64);
  EXPECT_EQ(toy.song().bpm, 174.0);
  EXPECT_EQ(toy.song().position, std::nullopt);
}

TEST_F(InstrumentTest, AHostThatSaysLittleOrNonsenseLeavesTheTempoAlone) {
  const auto expect = [&](double bpm) {
    Render(64);
    EXPECT_EQ(toy.song().bpm, bpm);
    EXPECT_EQ(toy.song().bar, 4.0);
    EXPECT_EQ(toy.song().position, std::nullopt);
  };
  expect(120.0);  // No play head at all.
  testing::PlayHead host;
  toy.setPlayHead(&host);
  expect(120.0);
  host.now = juce::AudioPlayHead::PositionInfo();
  expect(120.0);
  host.now->setBpm(90.0);
  expect(90.0);
  constexpr double kNan = std::numeric_limits<double>::quiet_NaN();
  for (double bpm : {0.0, -5.0, 1e9, kNan}) {
    host.Play(bpm, kNan);
    for (const auto& time : {juce::AudioPlayHead::TimeSignature{0, 4}, {4, 0}}) {
      host.now->setTimeSignature(time);
      expect(90.0);
    }
  }
  host.Play(90.0, 1e300);
  expect(90.0);
  host.now = juce::nullopt;
  expect(90.0);
}

// A synth that also sends what moves other things: two more outputs, and MIDI. Each output
// says which it is, and whether a key is down.
class SendingToy final : public Toy {
 public:
  SendingToy() : Toy({"First", "Second"}) {}
  bool producesMidi() const override { return true; }

  std::string bypasses;  // Of each stretch it rendered.
  int offs = 0;          // The stretches it was given no first output for.

 private:
  void RenderMore(std::span<float* const> outs, int samples) override {
    bypasses += bypassed() ? 'b' : 'p';
    offs += outs[0] == nullptr ? 1 : 0;
    for (size_t i = 0; i < outs.size(); ++i) {
      const auto which = static_cast<float>(i + 1);
      if (outs[i] != nullptr) std::fill_n(outs[i], samples, held() ? which : -which);
    }
  }
  void Send(juce::MidiBuffer& midi) override {
    midi.clear();
    if (!bypassed()) midi.addEvent(juce::MidiMessage::controllerEvent(1, 20, 7), 3);
  }
};

class SendingTest : public ::testing::Test {
 protected:
  static juce::MidiBuffer NoteAt(int sample) {
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 60, juce::uint8{127}), sample);
    return midi;
  }
  static juce::AudioProcessor::BusesLayout Outputs(
      std::initializer_list<juce::AudioChannelSet> sets) {
    juce::AudioProcessor::BusesLayout layout;
    for (const auto& set : sets) layout.outputBuses.add(set);
    return layout;
  }

  juce::ScopedJuceInitialiser_GUI juce_;
  SendingToy toy;
};

TEST_F(SendingTest, MoreOutputsGetTheSameSamplesAsTheSound) {
  ASSERT_EQ(toy.getTotalNumOutputChannels(), 4);
  juce::AudioBuffer<float> audio(4, 512);
  auto midi = NoteAt(100);
  toy.processBlock(audio, midi);
  for (int i = 0; i < 512; ++i) {
    const bool held = i >= 100;
    ASSERT_EQ(audio.getSample(0, i), held ? 0.5f : 0.0f) << i;
    ASSERT_EQ(audio.getSample(1, i), held ? 0.5f : 0.0f) << i;
    ASSERT_EQ(audio.getSample(2, i), held ? 1.0f : -1.0f) << i;
    ASSERT_EQ(audio.getSample(3, i), held ? 2.0f : -2.0f) << i;
  }
}

TEST_F(SendingTest, AMonoSoundLeavesTheOthersTheirOwnChannels) {
  const auto mono = juce::AudioChannelSet::mono();
  ASSERT_TRUE(toy.setBusesLayout(Outputs({mono, mono, mono})));
  juce::AudioBuffer<float> audio(3, 64);
  auto midi = NoteAt(0);
  toy.processBlock(audio, midi);
  for (int i = 0; i < 64; ++i) {
    ASSERT_EQ(audio.getSample(0, i), 0.5f);
    ASSERT_EQ(audio.getSample(1, i), 1.0f);
    ASSERT_EQ(audio.getSample(2, i), 2.0f);
  }
}

TEST_F(SendingTest, AHostCanTurnAnOutputOffButNotWidenIt) {
  const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
  EXPECT_FALSE(toy.checkBusesLayoutSupported(Outputs({stereo, stereo, mono})));
  EXPECT_FALSE(toy.checkBusesLayoutSupported(Outputs({juce::AudioChannelSet(), mono, mono})));
  ASSERT_TRUE(toy.setBusesLayout(Outputs({stereo, juce::AudioChannelSet(), mono})));
  juce::AudioBuffer<float> audio(3, 64);
  auto midi = NoteAt(0);
  toy.processBlock(audio, midi);
  EXPECT_EQ(audio.getSample(1, 63), 0.5f);
  EXPECT_EQ(audio.getSample(2, 63), 2.0f);  // The second, where the first would have been.
  EXPECT_EQ(toy.offs, 1) << "It is told which is off";
}

TEST_F(SendingTest, ItsMidiGoesOutInPlaceOfWhatCameIn) {
  juce::AudioBuffer<float> audio(4, 64);
  auto midi = NoteAt(10);
  toy.processBlock(audio, midi);
  ASSERT_EQ(midi.getNumEvents(), 1);
  const auto sent = *midi.begin();
  EXPECT_TRUE(sent.getMessage().isControllerOfType(20));
  EXPECT_EQ(sent.samplePosition, 3);
}

// A host passes on whatever a plug-in that says it sends MIDI leaves there.
TEST_F(InstrumentTest, OneThatSendsNoMidiSaysSo) { EXPECT_FALSE(toy.producesMidi()); }

TEST_F(SendingTest, ABypassIsToldAndIsSilentInEveryOutput) {
  juce::AudioBuffer<float> audio(4, 64);
  auto midi = NoteAt(10);
  toy.processBlockBypassed(audio, midi);
  EXPECT_EQ(toy.bypasses, "bb");
  EXPECT_EQ(audio.getMagnitude(0, 64), 0.0f);
  EXPECT_EQ(midi.getNumEvents(), 0);
  midi.clear();
  toy.processBlock(audio, midi);
  EXPECT_EQ(toy.bypasses, "bbp");
  EXPECT_EQ(audio.getSample(3, 0), 2.0f);  // The key went down all the same.
}

TEST_F(InstrumentTest, PlaysInMonoOrStereo) {
  EXPECT_EQ(toy.getName(), "Toy");
  toy.prepareToPlay(96000, 512);
  EXPECT_EQ(toy.sample_rate, 96000.0f);
  const auto supports = [&](const juce::AudioChannelSet& channels) {
    juce::AudioProcessor::BusesLayout layout;
    layout.outputBuses.add(channels);
    return toy.checkBusesLayoutSupported(layout);
  };
  EXPECT_TRUE(supports(juce::AudioChannelSet::mono()));
  EXPECT_TRUE(supports(juce::AudioChannelSet::stereo()));
  EXPECT_FALSE(supports(juce::AudioChannelSet::create5point1()));
}

}  // namespace
}  // namespace audio
