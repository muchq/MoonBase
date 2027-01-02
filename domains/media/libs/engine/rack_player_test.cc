#include "domains/media/libs/engine/rack_player.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <memory>
#include <thread>

#include "domains/media/libs/engine/audio_out.h"
#include "domains/media/libs/engine/nonblocking.h"
#include "domains/media/libs/engine/testing/devices.h"

namespace engine {
namespace {

using testing::Outputs;

double Now() { return juce::Time::getMillisecondCounterHiRes() * 0.001; }

// Says where in a block its last event was.
class Ear final : public juce::AudioProcessor {
 public:
  Ear() : AudioProcessor(BusesProperties().withOutput("Out", juce::AudioChannelSet::stereo())) {}
  int position = -1;
  std::chrono::milliseconds takes{0};

  void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer& midi) override {
    const MayBlock may_block;  // As that is what it is for.
    std::this_thread::sleep_for(takes);
    if (!midi.isEmpty()) position = midi.getLastEventTime();
  }
  const juce::String getName() const override { return "Ear"; }
  void prepareToPlay(double, int) override {}
  void releaseResources() override {}
  bool acceptsMidi() const override { return true; }
  bool producesMidi() const override { return false; }
  double getTailLengthSeconds() const override { return 0.0; }
  int getNumPrograms() override { return 1; }
  int getCurrentProgram() override { return 0; }
  void setCurrentProgram(int) override {}
  const juce::String getProgramName(int) override { return {}; }
  void changeProgramName(int, const juce::String&) override {}
  bool hasEditor() const override { return false; }
  juce::AudioProcessorEditor* createEditor() override { return nullptr; }
  void getStateInformation(juce::MemoryBlock&) override {}
  void setStateInformation(const void*, int) override {}
};

class RackPlayerTest : public ::testing::Test {
 protected:
  void Play() {
    std::array<float, Outputs::kBlock> side;
    float* const sides[] = {side.data(), side.data()};
    outputs.playing->audioDeviceIOCallbackWithContext(nullptr, 0, sides, 2, Outputs::kBlock, {});
  }

  const juce::ScopedJuceInitialiser_GUI juce_;
  Outputs outputs;
  Board board{};
  Rack rack{board};
  RackPlayer player{rack, board.load};
};

TEST_F(RackPlayerTest, GetsTheRackReadyForTheOutput) {
  rack.Prepare(8000, 1);
  AudioOut out(player, {}, 128, std::make_unique<Outputs::Type>(outputs));
  EXPECT_EQ(rack.rate(), Outputs::kRate);
  EXPECT_EQ(rack.block(), 128);
}

// Or what is heard as a click would be gone before anyone looks.
TEST_F(RackPlayerTest, SaysTheMostOfItsTimeThatItTook) {
  AudioOut out(player, {}, 0, std::make_unique<Outputs::Type>(outputs));
  Ear ear;
  rack.Add(1, ear);
  ear.takes = std::chrono::milliseconds(50);  // About five times as long as a block.
  for (int i = 0; i < 4; ++i) Play();
  ear.takes = {};
  for (int i = 0; i < 50; ++i) Play();
  EXPECT_EQ(board.load.exchange(0.0f), 1.0f);
  Play();
  EXPECT_GT(board.load, 0.0f);
}

// As that is heard.
TEST_F(RackPlayerTest, OneBlockThatIsLateIsAllOfItsTime) {
  AudioOut out(player, {}, 0, std::make_unique<Outputs::Type>(outputs));
  Ear ear;
  rack.Add(1, ear);
  ear.takes = std::chrono::milliseconds(16);  // Half as long again as a block.
  Play();
  EXPECT_EQ(board.load, 1.0f);
}

// Or the number would jump about.
TEST_F(RackPlayerTest, OneBlockThatIsOnlySlowHardlyCounts) {
  AudioOut out(player, {}, 0, std::make_unique<Outputs::Type>(outputs));
  Ear ear;
  rack.Add(1, ear);
  float least = 1.0f;
  for (int i = 0; i < 10 && least > 0.3f; ++i) {  // As a busy machine may make one late.
    ear.takes = {};
    for (int quick = 0; quick < 50; ++quick) Play();
    board.load = 0.0f;
    ear.takes = std::chrono::milliseconds(5);  // About half of a block.
    Play();
    least = std::min(least, board.load.load());
  }
  EXPECT_LT(least, 0.3f);
}

TEST_F(RackPlayerTest, KeepsTimeWithTheKeyboards) {
  AudioOut out(player, {}, 0, std::make_unique<Outputs::Type>(outputs));
  Ear ear;
  rack.Add(1, ear);
  const double before = Now();
  Play();
  const double after = Now();
  constexpr double kLater = 0.005;  // About half of a block.
  rack.Send(1, juce::MidiMessage::noteOn(1, 60, 0.8f).withTimeStamp(after + kLater));
  Play();
  EXPECT_GE(ear.position, static_cast<int>(kLater * Outputs::kRate));
  EXPECT_LE(ear.position, static_cast<int>((after - before + kLater) * Outputs::kRate));
}

TEST_F(RackPlayerTest, KnowsHowMuchLaterTheOutputIsHeard) {
  outputs.delay = Outputs::kRate / 10;
  AudioOut out(player, {}, 0, std::make_unique<Outputs::Type>(outputs));
  rack.PlaySong(0);
  for (int i = 0; i < 20; ++i) Play();  // More than twice that, all at once.
  const double before = Now();
  Play();
  rack.Send(1, juce::MidiMessage::noteOn(1, 60, 0.8f).withTimeStamp(before));
  Play();
  double tick = 0;
  board.played.Take([&](const Played& played) { tick = played.tick; });
  EXPECT_GT(tick, 0);
  EXPECT_LT(tick, board.position - 2 * 0.1 * kTicksPerBeat);
}

}  // namespace
}  // namespace engine
