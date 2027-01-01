#include "domains/media/libs/engine/sound_file.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>
#include <numeric>
#include <vector>

namespace engine {
namespace {

// Of a Kaiser window, for 90 dB.
constexpr double kBeta = 9.0;
// Zeros of the sinc on each side. Wide enough to fall from 20 kHz to nothing by 22.05 kHz.
constexpr int kZeros = 64;
// Of what the lower rate can hold, to the middle of that fall.
constexpr double kPasses = 0.955;

// Of a file. What it takes to change the rate grows with how far apart the two are.
constexpr double kLowestRate = 2000.0, kHighestRate = 384000.0;

double Bessel(double x) {
  double sum = 1.0, term = 1.0;
  for (int i = 1; term > sum * 1e-12; ++i) {
    term *= x * x / (4.0 * i * i);
    sum += term;
  }
  return sum;
}

}  // namespace

std::unique_ptr<juce::AudioFormatReader> OpenSound(const juce::File& file, juce::String& error) {
  const auto name = file.getFullPathName();
  juce::AudioFormatManager formats;
  formats.registerFormat(new juce::WavAudioFormat(), true);
  formats.registerFormat(new juce::AiffAudioFormat(), false);
  std::unique_ptr<juce::InputStream> in = file.createInputStream();
  std::unique_ptr<juce::AudioFormatReader> reader(
      in == nullptr ? nullptr : formats.createReaderFor(std::move(in)));
  const auto fail = [&](const juce::String& why) {
    error = why;
    return nullptr;
  };
  // A sample takes a byte at least, whatever the file says. JUCE says 0 of one that was cut short.
  if (reader == nullptr || reader->numChannels == 0 || reader->sampleRate < kLowestRate ||
      reader->sampleRate > kHighestRate || reader->lengthInSamples <= 0 ||
      reader->lengthInSamples > file.getSize())
    return fail("Can't read " + name);
  if (static_cast<double>(reader->lengthInSamples) / reader->sampleRate > kLongestRecording ||
      reader->lengthInSamples > std::numeric_limits<int>::max())
    return fail(name + " is longer than an hour");
  return reader;
}

std::shared_ptr<const Recording> ReadRecording(const juce::File& file, double rate,
                                               juce::String& error) {
  const auto reader = OpenSound(file, error);
  if (reader == nullptr) return nullptr;
  const int samples = static_cast<int>(reader->lengthInSamples);
  juce::AudioBuffer<float> audio(std::min(2, static_cast<int>(reader->numChannels)), samples);
  if (!reader->read(&audio, 0, samples, 0, true, true)) {
    error = "Can't read " + file.getFullPathName();
    return nullptr;
  }
  for (int c = 0; c < audio.getNumChannels(); ++c)
    std::replace_if(
        audio.getWritePointer(c), audio.getWritePointer(c) + samples,
        [](float sample) { return !std::isfinite(sample); }, 0.0f);
  const int from = juce::roundToInt(reader->sampleRate), to = juce::roundToInt(rate);
  if (from != to) audio = Resample(audio, from, to);
  return std::make_shared<const Recording>(rate, std::move(audio));
}

juce::AudioBuffer<float> Resample(const juce::AudioBuffer<float>& audio, int from, int to) {
  // Sample n of what comes out is at n * down / up of what goes in, so it is in one of `up` places
  // between two of those, and each has its own row of factors.
  const int common = std::gcd(from, to), up = to / common, down = from / common;
  const double lower = std::min(1.0, static_cast<double>(to) / from);
  const int half = static_cast<int>(std::ceil(kZeros / lower)), taps = 2 * half;
  const double cutoff = lower * kPasses;
  const double whole = Bessel(kBeta);
  std::vector<float> rows(static_cast<size_t>(up) * static_cast<size_t>(taps));
  for (int row = 0; row < up; ++row) {
    float* const factors = rows.data() + static_cast<std::ptrdiff_t>(row) * taps;
    std::vector<double> exact(static_cast<size_t>(taps));
    for (int i = 0; i < taps; ++i) {
      const double x = i - half + 1 - static_cast<double>(row) / up, angle = std::numbers::pi * x;
      const double sinc = x == 0.0 ? cutoff : std::sin(angle * cutoff) / angle;
      const double along = x / half;
      exact[static_cast<size_t>(i)] =
          sinc * Bessel(kBeta * std::sqrt(std::max(0.0, 1.0 - along * along))) / whole;
    }
    const double sum = std::accumulate(exact.begin(), exact.end(), 0.0);
    for (int i = 0; i < taps; ++i)
      factors[i] = static_cast<float>(exact[static_cast<size_t>(i)] / sum);
  }

  // Up to the last of it, if that is between two samples.
  const auto length =
      static_cast<int>((static_cast<std::int64_t>(audio.getNumSamples()) * up + down - 1) / down);
  juce::AudioBuffer<float> out(audio.getNumChannels(), length);
  for (int c = 0; c < audio.getNumChannels(); ++c) {
    // Silence around it, so that each has all of its neighbours.
    std::vector<float> padded(static_cast<size_t>(audio.getNumSamples() + 2 * taps));
    std::copy_n(audio.getReadPointer(c), audio.getNumSamples(), padded.begin() + taps);
    float* const to_sample = out.getWritePointer(c);
    std::int64_t place = 0;  // In those parts of a sample.
    for (int n = 0; n < length; ++n, place += down) {
      const float* const near = padded.data() + taps + place / up - half + 1;
      const float* const factors = rows.data() + place % up * taps;
      // Eight sums at once, as one alone has to wait for each before it.
      std::array<float, 8> sums{};
      int i = 0;
      for (; i + 8 <= taps; i += 8)
        for (size_t j = 0; j < 8; ++j)
          sums[j] += near[static_cast<size_t>(i) + j] * factors[static_cast<size_t>(i) + j];
      float sum = 0.0f;
      for (; i < taps; ++i) sum += near[i] * factors[i];
      to_sample[n] = std::accumulate(sums.begin(), sums.end(), sum);
    }
  }
  return out;
}

}  // namespace engine
