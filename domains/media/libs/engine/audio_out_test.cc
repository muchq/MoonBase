#include "domains/media/libs/engine/audio_out.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <vector>

#include "domains/media/libs/engine/testing/devices.h"

namespace engine {
namespace {

using testing::Outputs;
using testing::Settle;

class AudioOutTest : public ::testing::Test, public juce::AudioIODeviceCallback {
 protected:
  void SetUp() override { Launch(); }

  void Launch(const juce::String& output = {}, int buffer = 0) {
    out.reset();
    out.emplace(*this, output, buffer, std::make_unique<Outputs::Type>(outputs));
  }
  // One block, if anything plays.
  void Play() {
    std::array<float, Outputs::kBlock> side;
    float* const sides[] = {side.data(), side.data()};
    if (outputs.playing != nullptr)
      outputs.playing->audioDeviceIOCallbackWithContext(nullptr, 0, sides, 2, Outputs::kBlock, {});
  }

  const juce::ScopedJuceInitialiser_GUI juce_;
  Outputs outputs;
  std::optional<AudioOut> out;
  int blocks = 0, starts = 0;

 private:
  void audioDeviceAboutToStart(juce::AudioIODevice*) override { ++starts; }
  void audioDeviceStopped() override {}
  void audioDeviceIOCallbackWithContext(const float* const*, int, float* const* sides, int count,
                                        int samples,
                                        const juce::AudioIODeviceCallbackContext&) override {
    ++blocks;
    for (int side = 0; side < count; ++side) std::fill_n(sides[side], samples, 0.0f);
  }
};

TEST_F(AudioOutTest, PlaysWhatItIsGiven) {
  EXPECT_EQ(starts, 1);
  Play();
  EXPECT_EQ(blocks, 1);
  EXPECT_EQ(out->Outputs(), (juce::StringArray{"Speakers", "Headphones"}));
  EXPECT_EQ(out->SampleRate(), Outputs::kRate);
}

TEST_F(AudioOutTest, NeverOpensAnInput) {
  out->Choose("Headphones", 0);
  out->Choose("Headphones", 128);
  outputs.Become({"Speakers"});
  Settle();
  EXPECT_EQ(outputs.inputs, "");
}

TEST_F(AudioOutTest, AnOutputThatGoesFallsBackAndComesBack) {
  out->Choose("Headphones", 0);
  outputs.Become({"Speakers"});
  Settle();
  EXPECT_EQ(out->Playing(), "Speakers");
  EXPECT_EQ(out->output(), "Headphones");
  outputs.Become({"Speakers", "Headphones"});
  Settle();
  EXPECT_EQ(out->Playing(), "Headphones");

  outputs.names = {"Speakers"};
  Launch("Headphones");
  EXPECT_EQ(out->Playing(), "Speakers");
  EXPECT_EQ(out->output(), "Headphones");
}

// Nothing says that it changes.
TEST_F(AudioOutTest, FollowsTheSystemsOutput) {
  outputs.by_default = 1;
  out->Tick();
  EXPECT_EQ(out->Playing(), "Headphones");
  // And when the list changes first.
  outputs.Become({"Speakers", "Headphones", "Television"});
  Settle();
  outputs.by_default = 2;
  Play();  // Or it would count as one that has stopped.
  out->Tick();
  EXPECT_EQ(out->Playing(), "Television");
  out->Choose("Speakers", 0);
  outputs.by_default = 1;
  out->Tick();
  EXPECT_EQ(out->Playing(), "Speakers");
}

// As one does on Linux when it is pulled out, and nothing says so.
TEST_F(AudioOutTest, AnOutputThatStopsFallsBack) {
  out->Choose("Headphones", 0);
  Play();
  out->Tick();
  outputs.Die();
  outputs.broken = {"Headphones"};
  out->Tick();
  EXPECT_EQ(out->Playing(), "Speakers");
  Play();
  out->Tick();

  outputs.Die();
  outputs.broken = {"Speakers", "Headphones"};
  out->Tick();
  EXPECT_EQ(out->Playing(), "");
}

TEST_F(AudioOutTest, LeavesAnOutputThatPlays) {
  outputs.broken = {"Speakers"};
  Launch();
  EXPECT_EQ(out->Playing(), "Headphones");
  outputs.opened.clear();
  for (int i = 0; i < 4; ++i) {
    Play();
    out->Tick();
  }
  EXPECT_EQ(outputs.opened, "");
}

TEST_F(AudioOutTest, LeavesAnOutputThatIsOnlySlowToStart) {
  outputs.opened.clear();
  Launch();
  out->Tick();
  EXPECT_EQ(outputs.opened, "Speakers");
}

TEST_F(AudioOutTest, AnOutputPluggedInLaterPlays) {
  outputs.names = {};
  Launch();
  EXPECT_EQ(out->Playing(), "");
  outputs.Become({"Speakers"});
  Settle();
  EXPECT_EQ(out->Playing(), "Speakers");
}

TEST_F(AudioOutTest, AnOutputThatDoesNotOpenFallsBack) {
  outputs.broken = {"Headphones"};
  out->Choose("Headphones", 0);
  EXPECT_EQ(out->Playing(), "Speakers");
  outputs.broken = {"Speakers", "Headphones"};
  Launch();
  EXPECT_EQ(out->Playing(), "");
}

TEST_F(AudioOutTest, OpensOnlyWhatWasChosen) {
  outputs.opened.clear();
  Launch("Headphones", 128);
  EXPECT_EQ(outputs.opened, "Headphones");  // Without a blip from the other.
  EXPECT_EQ(out->BufferSize(), 128);
}

TEST_F(AudioOutTest, OffersBuffersNeitherTooShortToKeepUpNorSoLongThatTheyFeelLate) {
  EXPECT_EQ(out->BufferSizes(), (std::vector{64, 128, 256, 512}));
}

TEST_F(AudioOutTest, SaysWhenSomethingChanges) {
  int changes = 0;
  out->on_change = [&] { ++changes; };
  outputs.Become({"Speakers"});
  Settle();
  EXPECT_GT(changes, 0);
}

}  // namespace
}  // namespace engine
