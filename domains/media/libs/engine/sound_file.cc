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

// From one rate to another.
class Resampler {
 public:
  Resampler(int from, int to)
      // Sample n of what comes out is at n * down / up of what goes in, so it is in one of `up`
      // places between two of those, and each has its own row of factors.
      : up_(to / std::gcd(from, to)), down_(from / std::gcd(from, to)) {
    const double lower = std::min(1.0, static_cast<double>(to) / from);
    half_ = static_cast<int>(std::ceil(kZeros / lower));
    const double cutoff = lower * kPasses;
    const double whole = Bessel(kBeta);
    rows_.resize(static_cast<size_t>(up_) * static_cast<size_t>(taps()));
    for (int row = 0; row < up_; ++row) {
      float* const factors = rows_.data() + static_cast<std::ptrdiff_t>(row) * taps();
      std::vector<double> exact(static_cast<size_t>(taps()));
      for (int i = 0; i < taps(); ++i) {
        const double x = i - half_ + 1 - static_cast<double>(row) / up_,
                     angle = std::numbers::pi * x;
        const double sinc = x == 0.0 ? cutoff : std::sin(angle * cutoff) / angle;
        const double along = x / half_;
        exact[static_cast<size_t>(i)] =
            sinc * Bessel(kBeta * std::sqrt(std::max(0.0, 1.0 - along * along))) / whole;
      }
      const double sum = std::accumulate(exact.begin(), exact.end(), 0.0);
      for (int i = 0; i < taps(); ++i)
        factors[i] = static_cast<float>(exact[static_cast<size_t>(i)] / sum);
    }
  }

  int taps() const { return 2 * half_; }  // No sample hears any further than this.
  int LengthOf(int samples) const {
    return static_cast<int>((static_cast<std::int64_t>(samples) * up_ + down_ - 1) / down_);
  }
  // The last that goes in before the `n`th that comes out, or is there.
  int Before(int n) const { return static_cast<int>(static_cast<std::int64_t>(n) * down_ / up_); }

  int RoundOf(int samples) const {  // To the nearest.
    return static_cast<int>((static_cast<std::int64_t>(samples) * up_ + down_ / 2) / down_);
  }

  // `samples` of what comes out, from the `first`. `in` is the one at `at` of what goes in.
  void Make(const float* in, int at, int first, int samples, float* out) const {
    std::int64_t place = static_cast<std::int64_t>(first) * down_;  // In those parts of a sample.
    for (int n = 0; n < samples; ++n, place += down_) {
      const float* const near = in + (place / up_ - at) - half_ + 1;
      const float* const factors = rows_.data() + place % up_ * taps();
      // Eight sums at once, as one alone has to wait for each before it.
      std::array<float, 8> sums{};
      int i = 0;
      for (; i + 8 <= taps(); i += 8)
        for (size_t j = 0; j < 8; ++j)
          sums[j] += near[static_cast<size_t>(i) + j] * factors[static_cast<size_t>(i) + j];
      float sum = 0.0f;
      for (; i < taps(); ++i) sum += near[i] * factors[i];
      out[n] = std::accumulate(sums.begin(), sums.end(), sum);
    }
  }

 private:
  int up_, down_, half_ = 0;
  std::vector<float> rows_;
};

juce::AudioBuffer<float> Resample(const juce::AudioBuffer<float>& audio,
                                  const Resampler& resampler) {
  const int taps = resampler.taps(), samples = audio.getNumSamples();
  // Up to the last of it, if that is between two samples.
  juce::AudioBuffer<float> out(audio.getNumChannels(), resampler.LengthOf(samples));
  for (int c = 0; c < audio.getNumChannels(); ++c) {
    // Silence around it, so that each has all of its neighbours.
    std::vector<float> padded(static_cast<size_t>(samples + 2 * taps));
    std::copy_n(audio.getReadPointer(c), samples, padded.begin() + taps);
    resampler.Make(padded.data() + taps, 0, 0, out.getNumSamples(), out.getWritePointer(c));
  }
  return out;
}

// As it is where it goes round.
void AddSeam(const juce::AudioBuffer<float>& audio, const Resampler& resampler,
             Recording& recording) {
  const int taps = resampler.taps(), samples = audio.getNumSamples();
  recording.round = std::max(1, resampler.RoundOf(samples));
  // As far as the other end is heard.
  const int edge = std::min(recording.round, resampler.LengthOf(taps));
  recording.seam.setSize(audio.getNumChannels(), 2 * edge);
  for (int c = 0; c < audio.getNumChannels(); ++c) {
    const auto wrapped = [&](int i) {
      return audio.getSample(c, (i % samples + samples) % samples);
    };
    // Of each end, what it is made of.
    for (const int first : {recording.round - edge, 0}) {
      const int begin = resampler.Before(first), end = resampler.Before(first + edge) + 2;
      std::vector<float> near(static_cast<size_t>(end - begin + 2 * taps));
      for (size_t i = 0; i < near.size(); ++i)
        near[i] = wrapped(begin - taps + static_cast<int>(i));
      resampler.Make(near.data() + taps, begin, first, edge,
                     recording.seam.getWritePointer(c, first == 0 ? edge : 0));
    }
  }
}

}  // namespace

std::unique_ptr<juce::AudioFormatReader> OpenSound(const juce::File& file, juce::String& error) {
  const auto name = file.getFileName();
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
  if (reader == nullptr && file.existsAsFile()) return fail(name + " isn't a WAV or AIFF file");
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

double LoudUntil(juce::AudioFormatReader& sound, double from, float quiet) {
  juce::AudioBuffer<float> audio(static_cast<int>(sound.numChannels), 4096);
  double until = from;
  for (auto at = static_cast<juce::int64>(from * sound.sampleRate); at < sound.lengthInSamples;
       at += audio.getNumSamples()) {
    sound.read(&audio, 0, audio.getNumSamples(), at, true, true);  // Silent after its end.
    for (int i = audio.getNumSamples(); --i >= 0;)
      if (audio.getMagnitude(i, 1) > quiet) {
        until = std::max(until, static_cast<double>(at + i + 1) / sound.sampleRate);
        break;
      }
  }
  return until;
}

std::shared_ptr<const Recording> ReadRecording(const juce::File& file, double rate,
                                               juce::String& error) {
  const auto reader = OpenSound(file, error);
  if (reader == nullptr) return nullptr;
  const int samples = static_cast<int>(reader->lengthInSamples);
  juce::AudioBuffer<float> audio(std::min(2, static_cast<int>(reader->numChannels)), samples);
  if (!reader->read(&audio, 0, samples, 0, true, true)) {
    error = "Can't read " + file.getFileName();
    return nullptr;
  }
  for (int c = 0; c < audio.getNumChannels(); ++c)
    std::replace_if(
        audio.getWritePointer(c), audio.getWritePointer(c) + samples,
        [](float sample) { return !std::isfinite(sample); }, 0.0f);
  const int from = juce::roundToInt(reader->sampleRate), to = juce::roundToInt(rate);
  if (from == to) return std::make_shared<const Recording>(rate, std::move(audio));
  const Resampler resampler(from, to);
  auto recording = std::make_shared<Recording>(rate, Resample(audio, resampler));
  AddSeam(audio, resampler, *recording);
  return recording;
}

juce::AudioBuffer<float> Resample(const juce::AudioBuffer<float>& audio, int from, int to) {
  return Resample(audio, Resampler(from, to));
}

}  // namespace engine
