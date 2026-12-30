#ifndef DOMAINS_MEDIA_LIBS_AUDIO_TESTING_PLUGIN_TEST_H
#define DOMAINS_MEDIA_LIBS_AUDIO_TESTING_PLUGIN_TEST_H

#include <gtest/gtest.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <memory>
#include <stdexcept>

#include "domains/media/libs/audio/testing/play_head.h"

namespace audio::testing {

inline constexpr int kRate = 48000;

// Drives the plug-in it is linked with the way a host does: only through AudioProcessor.
class PluginTest : public ::testing::Test {
 protected:
  PluginTest() { plugin->prepareToPlay(kRate, 512); }

  juce::RangedAudioParameter& Parameter(const juce::String& id) { return Parameter(*plugin, id); }

  static juce::RangedAudioParameter& Parameter(juce::AudioProcessor& from, const juce::String& id) {
    for (auto* parameter : from.getParameters()) {
      auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(parameter);
      if (ranged != nullptr && ranged->getParameterID() == id) return *ranged;
    }
    throw std::runtime_error("no parameter " + id.toStdString());
  }

  juce::AudioBuffer<float> Render(int samples, juce::MidiBuffer midi = {}) {
    juce::AudioBuffer<float> audio(plugin->getTotalNumOutputChannels(), samples);
    // Hosts reuse buffers, so an instrument has to overwrite what it is given.
    for (int c = 0; c < audio.getNumChannels(); ++c)
      juce::FloatVectorOperations::fill(audio.getWritePointer(c), 9.0f, samples);
    plugin->processBlock(audio, midi);
    return audio;
  }

  static juce::MidiBuffer At(int sample, const juce::MidiMessage& message) {
    juce::MidiBuffer midi;
    midi.addEvent(message, sample);
    return midi;
  }

  static juce::MidiMessage Note(int note = 60) {
    return juce::MidiMessage::noteOn(1, note, juce::uint8{127});
  }

  // Half a second of a note, with the mod wheel already there.
  struct Struck {
    float brightness;  // How fast it moves for how loud it is.
    float peak;
  };
  Struck Strike(int note, int velocity, int wheel) {
    plugin->reset();
    auto midi = At(0, juce::MidiMessage::controllerEvent(1, 1, wheel));
    midi.addEvent(juce::MidiMessage::noteOn(1, note, static_cast<juce::uint8>(velocity)), 0);
    const auto audio = Render(kRate / 2, midi);
    float moved = 0.0f, all = 0.0f, last = 0.0f;
    for (int i = 0; i < audio.getNumSamples(); ++i) {
      const float now = audio.getSample(0, i);
      moved += (now - last) * (now - last);
      all += now * now;
      last = now;
    }
    return {std::sqrt(moved / all), audio.getMagnitude(0, audio.getNumSamples())};
  }

  juce::ScopedJuceInitialiser_GUI juce_;
  std::unique_ptr<juce::AudioProcessor> plugin{createPluginFilter()};
};

}  // namespace audio::testing

#endif
