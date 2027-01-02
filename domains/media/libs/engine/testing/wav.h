#ifndef DOMAINS_MEDIA_LIBS_ENGINE_TESTING_WAV_H
#define DOMAINS_MEDIA_LIBS_ENGINE_TESTING_WAV_H

#include <gtest/gtest.h>
#include <juce_audio_formats/juce_audio_formats.h>

#include <cstdint>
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

// One of the same sample all along that takes hardly any room on the disk, or time to write. As
// many as the 4 GB of a WAV file.
inline void WriteLong(const juce::File& file, int seconds, int rate) {
  file.deleteFile();
  const auto bytes = std::int64_t{seconds} * rate;
  juce::FileOutputStream to(file);
  to << "RIFF";
  to.writeInt(static_cast<int>(static_cast<std::uint32_t>(bytes + 36)));
  to << "WAVEfmt ";
  to.writeInt(16);
  to.writeShort(1);  // PCM, in mono.
  to.writeShort(1);
  to.writeInt(rate);
  to.writeInt(rate);
  to.writeShort(1);
  to.writeShort(8);
  to << "data";
  to.writeInt(static_cast<int>(static_cast<std::uint32_t>(bytes)));
  ASSERT_TRUE(to.setPosition(to.getPosition() + bytes - 1));
  to.writeByte(0);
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
