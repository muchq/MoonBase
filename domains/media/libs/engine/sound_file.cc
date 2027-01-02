#include "domains/media/libs/engine/sound_file.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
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
  std::int64_t LengthOf(std::int64_t samples) const { return (samples * up_ + down_ - 1) / down_; }
  // The last that goes in before the `n`th that comes out, or is there.
  std::int64_t Before(std::int64_t n) const { return n * down_ / up_; }

  std::int64_t RoundOf(std::int64_t samples) const {  // To the nearest.
    return (samples * up_ + down_ / 2) / down_;
  }

  // `samples` of what comes out, from the `first`. `in` is the one at `at` of what goes in.
  void Make(const float* in, std::int64_t at, std::int64_t first, int samples, float* out) const {
    std::int64_t place = first * down_;  // In those parts of a sample.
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
  juce::AudioBuffer<float> out(audio.getNumChannels(),
                               static_cast<int>(resampler.LengthOf(samples)));
  for (int c = 0; c < audio.getNumChannels(); ++c) {
    // Silence around it, so that each has all of its neighbours.
    std::vector<float> padded(static_cast<size_t>(samples + 2 * taps));
    std::copy_n(audio.getReadPointer(c), samples, padded.begin() + taps);
    resampler.Make(padded.data() + taps, 0, 0, out.getNumSamples(), out.getWritePointer(c));
  }
  return out;
}

// Fills `to` with `samples` of a file from `at` on, with silence around what it has.
using Source = std::function<bool(std::int64_t at, juce::AudioBuffer<float>& to)>;

// `samples` of what comes out of a file, from `first` on, to `at` in `out`.
bool Make(const Source& source, const Resampler& resampler, std::int64_t first, int samples,
          juce::AudioBuffer<float>& out, int at) {
  const int taps = resampler.taps();
  const auto begin = resampler.Before(first) - taps, end = resampler.Before(first + samples) + taps;
  juce::AudioBuffer<float> near(out.getNumChannels(), static_cast<int>(end - begin) + 2);
  if (!source(begin, near)) return false;
  for (int c = 0; c < out.getNumChannels(); ++c)
    resampler.Make(near.getReadPointer(c), begin, first, samples, out.getWritePointer(c, at));
  return true;
}

// As it is where a file of `samples` goes round.
bool AddSeam(const Source& source, std::int64_t samples, int channels, const Resampler& resampler,
             Recording& recording) {
  const Source wrapped = [&](std::int64_t at, juce::AudioBuffer<float>& to) {
    juce::AudioBuffer<float> part;
    for (int done = 0; done < to.getNumSamples();) {
      const auto from = ((at + done) % samples + samples) % samples;
      const int length =
          static_cast<int>(std::min<std::int64_t>(to.getNumSamples() - done, samples - from));
      part.setSize(channels, length);
      if (!source(from, part)) return false;
      for (int c = 0; c < channels; ++c) to.copyFrom(c, done, part, c, 0, length);
      done += length;
    }
    return true;
  };
  recording.round = std::max<std::int64_t>(1, resampler.RoundOf(samples));
  // As far as the other end is heard.
  const int edge =
      static_cast<int>(std::min(recording.round, resampler.LengthOf(resampler.taps())));
  recording.seam.setSize(channels, 2 * edge);
  return Make(wrapped, resampler, recording.round - edge, edge, recording.seam, 0) &&
         Make(wrapped, resampler, 0, edge, recording.seam, edge);
}

// Of its first two channels. What is no number is silent.
Source ReadsFrom(std::shared_ptr<juce::AudioFormatReader> reader) {
  // JUCE has silence for what a file has lost since, and says nothing.
  const auto size = reader->input->getTotalLength();
  return [reader = std::move(reader), size](std::int64_t at, juce::AudioBuffer<float>& to) {
    if (reader->input->getTotalLength() != size) return false;
    if (!reader->read(&to, 0, to.getNumSamples(), at, true, true)) return false;
    if (const auto* const in = dynamic_cast<juce::FileInputStream*>(reader->input);
        in != nullptr && in->getStatus().failed())
      return false;
    for (int c = 0; c < to.getNumChannels(); ++c)
      std::replace_if(
          to.getWritePointer(c), to.getWritePointer(c) + to.getNumSamples(),
          [](float sample) { return !std::isfinite(sample); }, 0.0f);
    return true;
  };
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
  if (static_cast<double>(reader->lengthInSamples) / reader->sampleRate > kLongestRecording)
    return fail(name + " is longer than a day");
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
                                               juce::String& error, double whole) {
  const std::shared_ptr<juce::AudioFormatReader> reader = OpenSound(file, error);
  if (reader == nullptr) return nullptr;
  const auto samples = reader->lengthInSamples;
  const int channels = std::min(2, static_cast<int>(reader->numChannels));
  const int from = juce::roundToInt(reader->sampleRate), to = juce::roundToInt(rate);
  const auto source = ReadsFrom(reader);
  const auto cant = [&] {
    error = "Can't read " + file.getFileName();
    return nullptr;
  };
  auto recording = std::make_shared<Recording>(rate);
  const auto resampler = from == to ? nullptr : std::make_shared<const Resampler>(from, to);
  if (resampler && !AddSeam(source, samples, channels, *resampler, *recording)) return cant();
  if (static_cast<double>(samples) > whole * reader->sampleRate) {
    recording->pieces = std::make_shared<LongSound>(
        resampler ? resampler->LengthOf(samples) : samples, channels,
        [source, resampler](std::int64_t first, juce::AudioBuffer<float>& piece) {
          return resampler ? Make(source, *resampler, first, piece.getNumSamples(), piece, 0)
                           : source(first, piece);
        });
    return recording;
  }
  juce::AudioBuffer<float> audio(channels, static_cast<int>(samples));
  if (!source(0, audio)) return cant();
  recording->audio = resampler ? Resample(audio, *resampler) : std::move(audio);
  return recording;
}

juce::AudioBuffer<float> Resample(const juce::AudioBuffer<float>& audio, int from, int to) {
  return Resample(audio, Resampler(from, to));
}

}  // namespace engine
