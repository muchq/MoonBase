#include "domains/media/libs/engine/render.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <utility>

#include "domains/media/libs/engine/chain.h"
#include "domains/media/libs/engine/delay.h"
#include "domains/media/libs/engine/rack.h"
#include "domains/media/libs/engine/sound_file.h"
#include "domains/media/libs/engine/sound_player.h"
#include "domains/media/libs/engine/sounds_ahead.h"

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
  Output(const Job::Output& of, double rate) : file(of.file), track(of.track), wav(of.file, rate) {}

  const juce::File file;
  const int track;
  Wav wav;
  juce::AudioBuffer<float> audio{kChannels, kRenderBlock};
  float peak = 0.0f;
};

}  // namespace

juce::Result Render(const Job& job, const std::vector<juce::AudioProcessor*>& plugins,
                    Board& board) {
  for (const auto& output : job.outputs)
    if (output.track < -static_cast<int>(job.buses.size()) ||
        output.track > static_cast<int>(job.tracks.size()))
      return juce::Result::fail("There is no track " + juce::String(output.track));
  std::map<juce::File, std::shared_ptr<const Recording>> recordings;
  for (const auto& bus : job.buses)
    for (const auto& sound : bus.sounds)
      if (auto& recording = recordings[sound.file]; recording == nullptr) {
        juce::String error;
        recording = ReadRecording(sound.file, job.rate, error);
        if (recording == nullptr) return juce::Result::fail(error);
      }
  auto timeline = job.timeline;
  timeline.loop = {};
  timeline.metronome = false;
  Rack rack(board);
  const juce::ScopeGuard leave([&] {  // As their play head goes with the rack.
    for (auto* const plugin : plugins) plugin->setPlayHead(nullptr);
  });
  rack.Prepare(job.rate, kRenderBlock);
  rack.SetTimeline(timeline);
  Chains chains;
  int last = static_cast<int>(job.tracks.size());
  const auto add = [&](Chain& chain, const auto& effects) {
    for (const auto& effect : effects) {
      chain.links.push_back({++last, true, effect.hears});
      rack.SetCurves(last, effect.curves);
    }
  };
  const auto route = [&](int owner, const auto& of) {
    add(chains[owner], of.effects);
    chains[owner].out = of.out;
    chains[owner].sends = of.sends;
    rack.SetMix(owner, of.mix);
    rack.SetCurves(owner, of.curves);
  };
  for (size_t i = 0; i < job.tracks.size(); ++i) {
    const int number = static_cast<int>(i) + 1;
    route(number, job.tracks[i]);
    rack.SetNotes(number, job.tracks[i].notes);
    chains[number].signals = job.tracks[i].signals;
  }
  std::vector<PlacedSound> all;
  for (size_t i = 0; i < job.buses.size(); ++i) {
    const int number = -static_cast<int>(i) - 1;
    chains[number].bus = true;
    route(number, job.buses[i]);
    std::vector<PlacedSound> sounds;
    for (const auto& [file, at, length, from, repeats] : job.buses[i].sounds)
      sounds.push_back({recordings.at(file), at, length, from, repeats});
    all.insert(all.end(), sounds.begin(), sounds.end());
    rack.SetSounds(number, std::move(sounds));
  }
  add(chains[kMix], job.effects);
  rack.SetMix(kMix, job.mix);
  rack.SetCurves(kMix, job.curves);
  rack.SetChains(chains);
  for (size_t i = 0; i < plugins.size(); ++i) rack.Add(static_cast<int>(i) + 1, *plugins[i]);
  rack.PlaySong(static_cast<double>(job.from));

  juce::AudioBuffer<float> mix(kChannels, kRenderBlock);
  std::vector<std::unique_ptr<Output>> outputs;
  std::vector<Rack::Tap> taps;
  for (const auto& output : job.outputs) {
    outputs.push_back(std::make_unique<Output>(output, job.rate));
    if (output.track != 0)
      taps.push_back({output.track, outputs.back()->audio.getArrayOfWritePointers()});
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
  // The mix is later than what goes into it, so theirs wait for it.
  const auto late = rack.latency();
  std::vector<std::pair<int, std::unique_ptr<Delay>>> waits;
  for (const auto& tap : taps) {
    const int wait = late.tracks + late.mix - rack.Arrives(tap.number);
    waits.emplace_back(wait, std::make_unique<Delay>(wait, 1));
  }
  std::vector<std::shared_ptr<LongSound>> pieces;
  for (const auto& [file, recording] : recordings)
    if (recording->pieces) pieces.push_back(recording->pieces);
  const auto lost = [&](const Ahead& each) {
    const auto of = std::ranges::find_if(
        recordings, [&](const auto& recording) { return recording.second->pieces == each.sound; });
    return juce::Result::fail("Can't read " + of->first.getFileName());
  };
  auto read_all = juce::Result::ok();
  const double start = tempo.SecondsAt(static_cast<double>(job.from)),
               latest = static_cast<double>(late.tracks + late.mix) / job.rate;
  // Nobody hears this, so it waits for the disk.
  const auto read = [&](double now) {
    std::vector<Ahead> near;
    AddAhead(all, tempo, start + now - latest - kBehind, latest + kBehind + kAhead, near);
    KeepOnly(near, pieces);
    for (const auto& each : near)
      if (!each.sound->Read(each.piece)) read_all = lost(each);
  };
  juce::int64 asked = 0, until = 0;  // How far what was read reaches.
  const auto play = [&](int samples) {
    if (!pieces.empty() && asked + samples > until) {
      read(static_cast<double>(asked) / job.rate);
      until = asked + in_samples(kAhead / 2);
    }
    rack.Play(mix.getArrayOfWritePointers(), kChannels, samples,
              static_cast<double>(asked) / job.rate, taps);
    for (size_t i = 0; i < taps.size(); ++i)
      waits[i].second->Play(taps[i].out, taps[i].out, samples, waits[i].first, asked == 0);
    asked += samples;
  };
  // Until the song's first sample has come through.
  for (int left = late.tracks + late.mix; left > 0; left -= kRenderBlock)
    play(std::min(left, kRenderBlock));

  const auto longest = length + (job.rings ? in_samples(kLongestRing) : 0);
  const auto fades = in_samples(1.0);
  juce::int64 at = 0, quiet = 0;
  while (at < longest && quiet < in_samples(kQuietFor)) {
    const int samples = static_cast<int>(std::min<juce::int64>(kRenderBlock, longest - at));
    const auto gain = [&](juce::int64 sample) {
      const auto left = static_cast<double>(longest - sample) / static_cast<double>(fades);
      return static_cast<float>(std::min(1.0, left));
    };
    play(samples);
    if (read_all.failed()) return read_all;
    float block_peak = 0.0f;
    for (const auto& output : outputs) {
      auto& audio = output->audio;
      if (output->track == 0)
        for (int c = 0; c < kChannels; ++c) audio.copyFrom(c, 0, mix, c, 0, samples);
      const float loudest = audio.getMagnitude(0, samples);
      output->peak = std::max(output->peak, loudest);
      block_peak = std::max(block_peak, loudest);
      if (at >= length) audio.applyGainRamp(0, samples, gain(at), gain(at + samples));
      if (!output->wav.Write(audio, samples)) return failed(*output);
    }
    at += samples;
    quiet = at > length && block_peak < kQuiet ? quiet + samples : 0;
  }
  float peak = 0.0f;
  bool any = false;
  for (const auto& output : outputs) {
    if (!output->wav.Finish()) return failed(*output);
    const bool silent = output->track != 0 && output->peak == 0.0f;
    if (silent && !output->file.deleteFile()) return failed(*output);
    any |= !silent;
    peak = std::max(peak, output->peak);
  }
  if (!any) return juce::Result::fail("Nothing audible");
  board.peak = peak;  // The rack's is of the mix, which may be in none of them.
  return juce::Result::ok();
}

}  // namespace engine
