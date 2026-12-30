#include "domains/media/libs/engine/render.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <memory>
#include <utility>

#include "domains/media/libs/engine/rack.h"

namespace engine {
namespace {

constexpr int kChannels = 2;

class Wav {
 public:
  Wav(const juce::File& file, double rate) {
    auto stream = std::make_unique<juce::FileOutputStream>(file);
    if (stream->failedToOpen()) return;
    if (stream->getPosition() > 0) {  // Or it would go on after what is there.
      stream->setPosition(0);
      stream->truncate();
    }
    file_ = stream.get();
    std::unique_ptr<juce::OutputStream> out = std::move(stream);
    writer_ = juce::WavAudioFormat().createWriterFor(
        out, juce::AudioFormatWriterOptions()
                 .withSampleRate(rate)
                 .withNumChannels(kChannels)
                 .withBitsPerSample(32)
                 .withSampleFormat(juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
  }

  bool Write(const juce::AudioBuffer<float>& audio, int samples) {
    return writer_ != nullptr &&
           writer_->writeFromFloatArrays(audio.getArrayOfReadPointers(), kChannels, samples);
  }
  // Whether it is all there.
  bool Finish() {
    writer_->flush();
    file_->flush();
    // A write that was cut short is no error to it, though it goes on as if it had written it all.
    return file_->getStatus().wasOk() && file_->getFile().getSize() == file_->getPosition();
  }

 private:
  juce::FileOutputStream* file_ = nullptr;  // The writer's.
  std::unique_ptr<juce::AudioFormatWriter> writer_;
};

struct Output {
  Output(const juce::File& to, Board& board, double rate) : file(to), rack(board), wav(to, rate) {}
  ~Output() {
    for (auto* const plugin : plugins) plugin->setPlayHead(nullptr);  // Which goes with the rack.
  }

  const juce::File file;
  std::vector<juce::AudioProcessor*> plugins;
  Rack rack;
  Wav wav;
};

}  // namespace

juce::Result Render(const Job& job, const std::vector<std::vector<juce::AudioProcessor*>>& plugins,
                    Board& board) {
  auto timeline = job.timeline;
  timeline.loop = {};
  timeline.metronome = false;
  std::vector<std::unique_ptr<Output>> outputs;
  int number = 0;
  for (size_t i = 0; i < job.outputs.size(); ++i) {
    const auto& [file, tracks] = job.outputs[i];
    outputs.push_back(std::make_unique<Output>(file, board, job.rate));
    outputs.back()->plugins = plugins[i];
    auto& rack = outputs.back()->rack;
    rack.Prepare(job.rate, kRenderBlock);
    rack.SetTimeline(timeline);
    for (size_t j = 0; j < tracks.size(); ++j) {
      rack.Add(++number, *plugins[i][j]);
      rack.SetNotes(number, tracks[j].notes);
    }
    rack.PlaySong(static_cast<double>(job.from));
  }
  const auto failed = [](const Output& output) {
    return juce::Result::fail("Can't write to " + output.file.getFullPathName());
  };

  const TempoMap tempo(timeline.tempo);
  const auto in_samples = [&](double seconds) {
    return static_cast<juce::int64>(std::llround(seconds * job.rate));
  };
  const auto length = in_samples(tempo.SecondsAt(static_cast<double>(job.to)) -
                                 tempo.SecondsAt(static_cast<double>(job.from)));
  const auto longest = length + (job.rings ? in_samples(kLongestRing) : 0);
  const auto fades = in_samples(1.0);
  juce::AudioBuffer<float> audio(kChannels, kRenderBlock);
  juce::int64 at = 0, quiet = 0;
  while (at < longest && quiet < in_samples(kQuietFor)) {
    const int samples = static_cast<int>(std::min<juce::int64>(kRenderBlock, longest - at));
    const auto gain = [&](juce::int64 sample) {
      const auto left = static_cast<double>(longest - sample) / static_cast<double>(fades);
      return static_cast<float>(std::min(1.0, left));
    };
    float peak = 0.0f;
    for (const auto& output : outputs) {
      output->rack.Play(audio.getArrayOfWritePointers(), kChannels, samples,
                        static_cast<double>(at) / job.rate);
      if (at >= length) {
        peak = std::max(peak, audio.getMagnitude(0, samples));
        audio.applyGainRamp(0, samples, gain(at), gain(at + samples));
      }
      if (!output->wav.Write(audio, samples)) return failed(*output);
    }
    at += samples;
    quiet = at > length && peak < kQuiet ? quiet + samples : 0;
  }
  for (const auto& output : outputs)
    if (!output->wav.Finish()) return failed(*output);
  return juce::Result::ok();
}

}  // namespace engine
