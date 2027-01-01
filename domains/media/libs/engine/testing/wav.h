#ifndef DOMAINS_MEDIA_LIBS_ENGINE_TESTING_WAV_H
#define DOMAINS_MEDIA_LIBS_ENGINE_TESTING_WAV_H

#include <gtest/gtest.h>
#include <juce_audio_formats/juce_audio_formats.h>

#include <memory>

namespace engine::testing {

// Writes `audio` to `file`, as floating point unless another format says what it can.
inline void WriteSound(
    const juce::File& file, const juce::AudioBuffer<float>& audio, double rate = 48000,
    std::unique_ptr<juce::AudioFormat> format = std::make_unique<juce::WavAudioFormat>(),
    int bits = 32) {
  file.deleteFile();
  std::unique_ptr<juce::OutputStream> out = file.createOutputStream();
  ASSERT_NE(out, nullptr);
  auto options = juce::AudioFormatWriterOptions()
                     .withSampleRate(rate)
                     .withNumChannels(audio.getNumChannels())
                     .withBitsPerSample(bits);
  if (bits == 32)
    options = options.withSampleFormat(juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
  const auto writer = format->createWriterFor(out, options);
  ASSERT_NE(writer, nullptr);
  ASSERT_TRUE(writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples()));
}

// Each sample tells which it is: `step` more than the last, from `first`.
inline juce::AudioBuffer<float> Ramp(int samples, float first, float step, int channels = 2) {
  juce::AudioBuffer<float> audio(channels, samples);
  for (int c = 0; c < channels; ++c)
    for (int i = 0; i < samples; ++i)
      audio.setSample(c, i, (first + step * static_cast<float>(i)) * (c == 0 ? 1.0f : -1.0f));
  return audio;
}

}  // namespace engine::testing

#endif
