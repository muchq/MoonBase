#include "domains/media/libs/audio/host/loader.h"

#include <gtest/gtest.h>

namespace audio::host {
namespace {

// <Name>_host_test has the rest: every plug-in here goes through Load.
TEST(LoaderTest, SaysWhyAPluginIsNotThere) {
  const juce::ScopedJuceInitialiser_GUI juce;
  juce::VST3PluginFormatHeadless format;
  juce::PluginDescription gone;
  gone.pluginFormatName = "VST3";
  gone.fileOrIdentifier = "/nonexistent/Gone.vst3";
  juce::String error;
  EXPECT_EQ(Load(format, gone, 48000, 512, error), nullptr);
  EXPECT_TRUE(error.isNotEmpty());
}

}  // namespace
}  // namespace audio::host
