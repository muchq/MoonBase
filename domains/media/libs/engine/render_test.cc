#include "domains/media/libs/engine/render.h"

#include <gtest/gtest.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <sys/resource.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <csignal>
#include <functional>
#include <memory>
#include <vector>

#include "domains/media/libs/engine/loader.h"
#include "domains/media/libs/engine/nonblocking.h"
#include "domains/media/libs/engine/rack.h"
#include "domains/media/libs/engine/sound_file.h"
#include "domains/media/libs/engine/testing/instrument.h"
#include "domains/media/libs/engine/testing/wav.h"

namespace engine {
namespace {

constexpr double kRate = 48000;
constexpr Tick kBeat = kTicksPerBeat;
constexpr int kBeatSamples = 24000;  // At 120.

// A tone for as long as a key is held, which then dies away by `keeps` with each sample. It depends
// on the tempo too, as one with an echo would.
class Tone final : public testing::Instrument {
 public:
  explicit Tone(double keeps = 0.0) : keeps_(keeps) {}

  void prepareToPlay(double, int) override { gain_ = 0.0, held_ = false, at_ = 0; }
  void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override {
    const auto place = getPlayHead()->getPosition();
    if (place) bpm_ = place->getBpm().orFallback(0);
    offline = isNonRealtime();
    played += audio.getNumSamples();
    auto event = midi.begin();
    for (int i = 0; i < audio.getNumSamples(); ++i, ++at_) {
      for (; event != midi.end() && (*event).samplePosition == i; ++event) {
        const auto message = (*event).getMessage();
        if (message.isNoteOnOrOff()) held_ = message.isNoteOn();
        if (message.isNoteOn()) at_ = 0, gain_ = level, key_ = message.getNoteNumber();
      }
      const auto sample = static_cast<float>(gain_ * (turned ? turned->get() : 1.0f) *
                                             std::cos(at_ * key_ * bpm_ * 1e-5));
      audio.setSample(0, i, sample);
      audio.setSample(1, i, -sample / 2);
      if (!held_) gain_ *= keeps_;
    }
  }

  double level = 0.25;
  juce::AudioParameterFloat* turned = nullptr;  // Multiplies it too, if there is one.
  bool offline = false;
  int played = 0;  // Samples.

 private:
  const double keeps_;
  double gain_ = 0.0, bpm_ = 0.0;
  bool held_ = false;
  int at_ = 0, key_ = 0;
};

// Halves, late.
class Late final : public testing::Instrument {
 public:
  explicit Late(int late) : Instrument(2, 2), late_(late) {
    setLatencySamples(late);
    prepareToPlay(0, 0);
  }
  void prepareToPlay(double, int) override {
    for (auto& kept : kept_) kept.assign(1 << 17, 0.0f);
  }
  void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer&) override {
    for (int i = 0; i < audio.getNumSamples(); ++i, ++at_)
      for (int c = 0; c < 2; ++c) {
        auto& kept = kept_[static_cast<size_t>(c)];
        kept[at_ % kept.size()] = audio.getSample(c, i) / 2;
        audio.setSample(c, i, kept[(at_ + kept.size() - static_cast<size_t>(late_)) % kept.size()]);
      }
  }

 private:
  const int late_;
  std::array<std::vector<float>, 2> kept_;
  size_t at_ = 0;
};

class RenderTest : public ::testing::Test {
 protected:
  RenderTest() { folder.createDirectory(); }
  ~RenderTest() override { folder.deleteRecursively(); }

  static std::vector<Job::Track> Tracks(std::vector<std::vector<Note>> all) {
    std::vector<Job::Track> tracks;
    for (auto& notes : all) tracks.push_back({{}, {}, std::move(notes)});
    return tracks;
  }
  static juce::AudioBuffer<float> Read(const juce::File& file, double rate = kRate) {
    juce::WavAudioFormat wav;
    const std::unique_ptr<juce::AudioFormatReader> reader(
        wav.createReaderFor(file.createInputStream().release(), true));
    if (reader == nullptr) return {};
    EXPECT_EQ(reader->sampleRate, rate);
    EXPECT_EQ(reader->numChannels, 2u);
    EXPECT_TRUE(reader->usesFloatingPointData);
    juce::AudioBuffer<float> audio(2, static_cast<int>(reader->lengthInSamples));
    reader->read(&audio, 0, audio.getNumSamples(), 0, true, true);
    return audio;
  }
  // As the engine plays it, in blocks of this many.
  juce::AudioBuffer<float> Live(const Job& job, const std::vector<juce::AudioProcessor*>& plugins,
                                int samples, int block) {
    Rack rack(board);
    rack.Prepare(job.rate, block);
    rack.SetTimeline(job.timeline);
    Chains chains;
    for (size_t i = 0; i < job.tracks.size(); ++i)
      chains[static_cast<int>(i) + 1].signals = job.tracks[i].signals;
    rack.SetChains(chains);
    for (size_t i = 0; i < plugins.size(); ++i) {
      rack.Add(static_cast<int>(i) + 1, *plugins[i]);
      rack.SetNotes(static_cast<int>(i) + 1, job.tracks[i].notes);
      rack.SetCurves(static_cast<int>(i) + 1, job.tracks[i].curves);
    }
    rack.PlaySong(static_cast<double>(job.from));
    juce::AudioBuffer<float> audio(2, samples);
    for (int at = 0; at < samples; at += block) {
      const std::array out{audio.getWritePointer(0, at), audio.getWritePointer(1, at)};
      rack.Play(out.data(), 2, std::min(block, samples - at), at / job.rate);
    }
    return audio;
  }
  static void ExpectSame(const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b) {
    ASSERT_EQ(a.getNumSamples(), b.getNumSamples());
    for (int c = 0; c < 2; ++c)
      for (int i = 0; i < a.getNumSamples(); ++i)
        ASSERT_EQ(a.getSample(c, i), b.getSample(c, i)) << "sample " << i;
  }

  const juce::File folder = juce::File(::testing::TempDir()).getChildFile("render");
  const juce::File song = folder.getChildFile("Song.wav"), one = folder.getChildFile("One.wav"),
                   two = folder.getChildFile("Two.wav");
  std::unique_ptr<Board> shared = std::make_unique<Board>();
  Board& board = *shared;
};

// The promise in #2109: an export has the samples that playing it does.
TEST_F(RenderTest, HasTheSamplesOfPlayingItLive) {
  const Job job{.tracks = Tracks({{{0, kBeat, 60, 100}, {kBeat + 7, 333, 64, 100}},
                                  {{500, 2 * kBeat, 67, 100}}}),
                .outputs = {{song}},
                .timeline = {.tempo = {{0, 120}, {kBeat + 100, 97.3}, {2 * kBeat, 180}}},
                .to = 4 * kBeat};
  Tone a(0.999), b(0.99);
  ASSERT_TRUE(Render(job, {&a, &b}, board).wasOk());
  const auto rendered = Read(song);
  EXPECT_GT(rendered.getMagnitude(0, rendered.getNumSamples()), 0.25f);
  for (const int block : {64, 480, 1024}) {
    SCOPED_TRACE(block);
    Tone c(0.999), d(0.99);
    ExpectSame(rendered, Live(job, {&c, &d}, rendered.getNumSamples(), block));
  }
}

TEST_F(RenderTest, HasTheSamplesOfPlayingSoundsLive) {
  const auto file = folder.getChildFile("Loop.wav");
  testing::WriteSound(file, testing::Ramp(kBeatSamples, 0.5f, -1e-5f), 44100);
  Job job{.buses = {{.sounds = {{file, 0, kBeat},
                                {file, kBeat + 1, 300, 0.1},
                                {file, 900, 99},
                                {file, 77, 2 * kBeat, 0.3, true}}}},
          .outputs = {{song}},
          .timeline = {.tempo = {{0, 120}, {kBeat + 100, 97.3}}},
          .to = 3 * kBeat};
  ASSERT_TRUE(Render(job, {}, board).wasOk());
  const auto rendered = Read(song);
  EXPECT_GT(rendered.getMagnitude(0, rendered.getNumSamples()), 0.5f);
  juce::String error;
  const auto recording = ReadRecording(file, kRate, error);
  for (const int block : {64, 480, 1024}) {
    SCOPED_TRACE(block);
    Rack rack(board);
    rack.Prepare(kRate, block);
    rack.SetTimeline(job.timeline);
    rack.SetChains({{-1, {.bus = true}}});
    std::vector<PlacedSound> sounds;
    for (const auto& sound : job.buses[0].sounds)
      sounds.push_back({recording, sound.at, sound.length, sound.from, sound.repeats});
    rack.SetSounds(-1, sounds);
    rack.PlaySong(0);
    juce::AudioBuffer<float> live(2, rendered.getNumSamples());
    for (int at = 0; at < live.getNumSamples(); at += block) {
      const std::array out{live.getWritePointer(0, at), live.getWritePointer(1, at)};
      rack.Play(out.data(), 2, std::min(block, live.getNumSamples() - at), 0.0);
    }
    ExpectSame(rendered, live);
  }
}

// Or it would be a song with something missing.
TEST_F(RenderTest, SaysWhichSoundItCannotRead) {
  const auto file = folder.getChildFile("None.wav");
  const auto result = Render(
      {.buses = {{.sounds = {{file, 0, kBeat}}}}, .outputs = {{song}}, .to = kBeat}, {}, board);
  EXPECT_EQ(result.getErrorMessage(), "Can't read None.wav");
  EXPECT_FALSE(song.exists());
}

// Each jumps about in its file, and only parts of it are in memory.
TEST_F(RenderTest, ALongSoundIsTheSameAsOneThatIsWhole) {
  const auto file = folder.getChildFile("Long.wav");
  testing::WriteSound(file, testing::Ramp(30 * 44100, -0.5f, 7e-7f), 44100);
  const Job job{.buses = {{.sounds = {{file, 0, 10 * kBeat, 3.3},
                                      {file, 12 * kBeat + 5, 20 * kBeat, 25.0, true},
                                      {file, 20 * kBeat, 10 * kBeat}}}},
                .outputs = {{song}},
                .from = kBeat,
                .to = 36 * kBeat};
  ASSERT_TRUE(Render(job, {}, board).wasOk());
  const auto rendered = Read(song);
  EXPECT_GT(rendered.getMagnitude(0, rendered.getNumSamples()), 0.4f);
  juce::String error;
  const auto recording = ReadRecording(file, kRate, error, 60);
  ASSERT_TRUE(recording && !recording->pieces);
  Rack rack(board);
  rack.Prepare(kRate, 512);
  rack.SetChains({{-1, {.bus = true}}});
  std::vector<PlacedSound> sounds;
  for (const auto& sound : job.buses[0].sounds)
    sounds.push_back({recording, sound.at, sound.length, sound.from, sound.repeats});
  rack.SetSounds(-1, sounds);
  rack.PlaySong(static_cast<double>(job.from));
  juce::AudioBuffer<float> live(2, rendered.getNumSamples());
  for (int at = 0; at < live.getNumSamples(); at += 512) {
    const std::array out{live.getWritePointer(0, at), live.getWritePointer(1, at)};
    rack.Play(out.data(), 2, std::min(512, live.getNumSamples() - at), 0.0);
  }
  ExpectSame(rendered, live);
}

// Takes a file away once it has played for a while.
class Deletes final : public testing::Instrument {
 public:
  explicit Deletes(juce::File file) : Instrument(2, 2), file_(std::move(file)) {}
  void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer&) override {
    const MayBlock may_block;  // As that is what it is for.
    played_ += audio.getNumSamples();
    if (played_ > kRate) file_.deleteFile();
  }

 private:
  const juce::File file_;
  int played_ = 0;
};

TEST_F(RenderTest, SaysWhichSoundWentMissingMeanwhile) {
  const auto file = folder.getChildFile("Gone.wav");
  testing::WriteSound(file, testing::Ramp(30 * 48000, 0.5f, 0.0f));
  Deletes deletes(file);
  const auto result = Render({.buses = {{.effects = {{}}, .sounds = {{file, 0, 60 * kBeat}}}},
                              .outputs = {{song}},
                              .to = 60 * kBeat},
                             {&deletes}, board);
  EXPECT_EQ(result.getErrorMessage(), "Can't read Gone.wav");
}

// The same is true of what moves, though the plug-ins are asked for other parts.
TEST_F(RenderTest, HasTheSamplesOfPlayingWhatMovesLive) {
  Job job{.tracks = Tracks({{{0, kBeat, 60, 100}, {kBeat + 7, 333, 64, 100}}}),
          .outputs = {{song}},
          .timeline = {.tempo = {{0, 120}, {kBeat + 100, 97.3}}},
          .to = 3 * kBeat};
  job.tracks[0].curves = {
      .volume = {{0, 0.0f}, {kBeat, -20.0f}, {kBeat, 0.0f}, {2 * kBeat, -9.0f}},
      .pan = {{100, -1.0f}, {2 * kBeat, 1.0f}},
      .parameters = {{"level", {{0, 1.0f}, {kBeat + 50, 0.1f}, {2 * kBeat, 1}}}}};
  Tone a(0.999);
  a.addParameter(a.turned = new juce::AudioParameterFloat({"level", 1}, "Level", 0.0f, 1.0f, 1.0f));
  ASSERT_TRUE(Render(job, {&a}, board).wasOk());
  const auto rendered = Read(song);
  EXPECT_GT(rendered.getMagnitude(0, rendered.getNumSamples()), 0.1f);
  auto still = job;
  still.tracks[0].curves = {};
  Tone b(0.999);
  EXPECT_NE(Live(still, {&b}, 4000, 64).getSample(0, 3999), rendered.getSample(0, 3999));
  for (const int block : {64, 480, 1024, 37}) {
    SCOPED_TRACE(block);
    Tone c(0.999);
    c.addParameter(c.turned =
                       new juce::AudioParameterFloat({"level", 1}, "Level", 0.0f, 1.0f, 1.0f));
    ExpectSame(rendered, Live(job, {&c}, rendered.getNumSamples(), block));
  }
}

// And of what one plug-in moves of another. Playing it live has to know which that is.
TEST_F(RenderTest, HasTheSamplesOfOnePluginMovingAnother) {
  Job job{.tracks = Tracks({{{0, 2 * kBeat, 60, 100}}, {{70, kBeat, 72, 100}}}),
          .outputs = {{song}},
          .timeline = {.tempo = {{0, 120}, {kBeat + 100, 97.3}}},
          .to = 3 * kBeat};
  job.tracks[1].signals = true;
  job.tracks[0].curves = {.volume = {{0, -20.0f}},
                          .parameters = {{"level", {{0, 0.5f}}}},
                          .signals = {{2, 0, Signal::To::kVolume, {}, 1.0f},
                                      {2, 1, Signal::To::kParameter, "level", 2.0f}}};
  const auto make = [] {
    auto tone = std::make_unique<Tone>(0.999);
    tone->addParameter(tone->turned =
                           new juce::AudioParameterFloat({"level", 1}, "Level", 0.0f, 1.0f, 1.0f));
    return tone;
  };
  const auto a = make();
  Tone b(0.9999);
  ASSERT_TRUE(Render(job, {a.get(), &b}, board).wasOk());
  const auto rendered = Read(song);
  auto still = job;
  still.tracks[0].curves.signals = {};
  const auto e = make();
  Tone f(0.9999);
  EXPECT_NE(Live(still, {e.get(), &f}, 4000, 64).getSample(0, 3999), rendered.getSample(0, 3999));
  for (const int block : {64, 480, 1024, 37}) {
    SCOPED_TRACE(block);
    const auto c = make();
    Tone d(0.9999);
    ExpectSame(rendered, Live(job, {c.get(), &d}, rendered.getNumSamples(), block));
  }
}

// Halves what it hears, unless it is turned.
class Turned final : public testing::Instrument {
 public:
  Turned() : Instrument(2, 2) {
    addParameter(level_ = new juce::AudioParameterFloat({"level", 1}, "Level", 0.0f, 1.0f, 0.5f));
  }
  void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer&) override {
    audio.applyGain(level_->get());
  }

 private:
  juce::AudioParameterFloat* level_;
};

TEST_F(RenderTest, MovesEffectsAndBusesToo) {
  const auto moves = [](Curves curves) { return Job::Effect{{}, {}, 0, std::move(curves)}; };
  const Curves full{.parameters = {{"level", {{0, 1.0f}}}}};
  Job job{.tracks = Tracks({{{0, 4 * kBeat, 0, 100}}}), .outputs = {{song}}, .to = kBeat};
  job.tracks[0].effects = {{}, {}};
  job.tracks[0].out = {-1};
  job.buses = {{.effects = {{}}}};
  job.effects = {{}};
  const auto loudest = [&] {
    Tone tone;
    std::array<Turned, 4> turned;
    EXPECT_TRUE(
        Render(job, {&tone, &turned[0], &turned[1], &turned[2], &turned[3]}, board).wasOk());
    const auto audio = Read(song);
    return audio.getMagnitude(0, 0, audio.getNumSamples());
  };
  EXPECT_EQ(loudest(), 0.25f / 16);
  job.tracks[0].effects[1] = moves(full);
  EXPECT_EQ(loudest(), 0.25f / 8);
  job.buses[0].effects[0] = moves(full);
  EXPECT_EQ(loudest(), 0.25f / 4);
  job.effects[0] = moves(full);
  EXPECT_EQ(loudest(), 0.25f / 2);
  job.buses[0].curves.pan = {{0, 1.0f}};
  EXPECT_EQ(loudest(), 0.0f);
}

// Or a song would begin with silence, and lose its end.
TEST_F(RenderTest, BeginsAndEndsInTimeHoweverLateItsEffectsAre) {
  Job job{.tracks = Tracks({{{0, kBeat, 60, 100}}, {{0, 2 * kBeat, 67, 100}}}),
          .outputs = {{song}},
          .to = 2 * kBeat};
  Tone a, b;
  ASSERT_TRUE(Render(job, {&a, &b}, board).wasOk());
  auto plain = Read(song);
  ASSERT_EQ(plain.getNumSamples(), 2 * kBeatSamples);
  plain.applyGain(0.25f);
  Late first(700), second(0), mix(33);
  job.tracks[0].effects = {{}};
  job.tracks[1].effects = {{}};
  job.effects = {{}};
  for (const auto part : {Loop{0, 2 * kBeat}, Loop{kBeat, 2 * kBeat}}) {
    job.from = part.start;
    ASSERT_TRUE(Render(job, {&a, &b, &first, &second, &mix}, board).wasOk());
    const auto late = Read(song);
    if (part.start == 0) ExpectSame(late, plain);
    EXPECT_EQ(late.getNumSamples(), (part.end - part.start) / kBeat * kBeatSamples);
  }
}

// Which is more than the rest wait for.
TEST_F(RenderTest, LosesNothingOfTheRestIfOneIsLaterThanASecond) {
  Job job{.tracks = Tracks({{{0, kBeat, 60, 100}}, {}}), .outputs = {{song}}, .to = 2 * kBeat};
  Tone a, b;
  ASSERT_TRUE(Render(job, {&a, &b}, board).wasOk());
  const auto plain = Read(song);
  job.tracks[1].effects = {{}};
  Late late(60000);
  ASSERT_TRUE(Render(job, {&a, &b, &late}, board).wasOk());
  ExpectSame(Read(song), plain);
}

// But for the silence at its start.
TEST_F(RenderTest, HasTheSamplesOfPlayingLateEffectsLive) {
  Job job{.tracks = Tracks({{{0, kBeat, 60, 100}}, {{500, kBeat, 67, 100}}}),
          .outputs = {{song}},
          .to = 2 * kBeat};
  job.tracks[0].effects = job.effects = {{}};
  Tone a(0.99), b(0.99);
  Late track(700), mix(33);
  ASSERT_TRUE(Render(job, {&a, &b, &track, &mix}, board).wasOk());
  const auto rendered = Read(song);
  Tone c(0.99), d(0.99);
  Late live_track(700), live_mix(33);
  Rack rack(board);
  rack.Prepare(kRate, 64);
  rack.SetChains({{1, {{{3}}}}, {kMix, {{{4}}}}});
  int number = 0;
  for (auto* const plugin :
       std::initializer_list<juce::AudioProcessor*>{&c, &d, &live_track, &live_mix})
    rack.Add(++number, *plugin);
  for (const int track_number : {1, 2})
    rack.SetNotes(track_number, job.tracks[static_cast<size_t>(track_number - 1)].notes);
  rack.PlaySong(0);
  juce::AudioBuffer<float> live(2, rendered.getNumSamples() + 733);
  for (int at = 0; at < live.getNumSamples(); at += 64) {
    const std::array out{live.getWritePointer(0, at), live.getWritePointer(1, at)};
    rack.Play(out.data(), 2, std::min(64, live.getNumSamples() - at), at / kRate);
  }
  EXPECT_EQ(live.getMagnitude(0, 733), 0.0f);
  juce::AudioBuffer<float> heard(2, rendered.getNumSamples());
  for (int side = 0; side < 2; ++side)
    heard.copyFrom(side, 0, live, side, 733, heard.getNumSamples());
  EXPECT_GT(rendered.getMagnitude(0, rendered.getNumSamples()), 0.1f);
  ExpectSame(rendered, heard);
}

// The mix's own effects act on all of them at once, so those are in none of these files.
TEST_F(RenderTest, TheFilesOfTracksWithEffectsLineUpWithTheSong) {
  Job job{.tracks = Tracks({{{0, kBeat, 60, 100}}, {{0, kBeat, 67, 100}}}),
          .outputs = {{song}, {one, 1}, {two, 2}},
          .to = 2 * kBeat};
  job.tracks[0].effects = {{}};
  job.effects = {{}};
  Tone a, b;
  Late track(700), mix(33);
  ASSERT_TRUE(Render(job, {&a, &b, &track, &mix}, board).wasOk());
  auto sum = Read(one);
  const auto other = Read(two), all = Read(song);
  EXPECT_NE(sum.getSample(0, 0), 0.0f);
  ASSERT_EQ(sum.getNumSamples(), 2 * kBeatSamples);
  for (int c = 0; c < 2; ++c) sum.addFrom(c, 0, other, c, 0, sum.getNumSamples());
  sum.applyGain(0.5f);
  ExpectSame(sum, all);
}

TEST_F(RenderTest, HasThemAtAnotherRateToo) {
  const Job job{.tracks = Tracks({{{0, kBeat, 60, 100}, {kBeat + 7, 333, 64, 100}}}),
                .outputs = {{song}},
                .to = 2 * kBeat,
                .rate = 44100};
  Tone tone(0.999), live(0.999);
  ASSERT_TRUE(Render(job, {&tone}, board).wasOk());
  const auto rendered = Read(song, 44100);
  EXPECT_EQ(rendered.getNumSamples(), 44100);
  ExpectSame(rendered, Live(job, {&live}, 44100, 64));
}

TEST_F(RenderTest, APartHasTheTempoThatItHasThere) {
  const Job job{.tracks = Tracks({{}}),
                .outputs = {{song}},
                .timeline = {.tempo = {{0, 120}, {kBeat, 60}}},
                .from = kBeat,
                .to = 2 * kBeat};
  Tone tone;
  ASSERT_TRUE(Render(job, {&tone}, board).wasOk());
  EXPECT_EQ(Read(song).getNumSamples(), 2 * kBeatSamples);
}

TEST_F(RenderTest, APartIsAsLongAsItIs) {
  const Job job{.tracks = Tracks(
                    {{{0, 960, 50, 100}, {kBeat, 8 * kBeat, 60, 100}, {3 * kBeat, 960, 70, 100}}}),
                .outputs = {{song}},
                .from = kBeat,
                .to = 3 * kBeat};
  Tone tone(0.999), live(0.999);
  ASSERT_TRUE(Render(job, {&tone}, board).wasOk());
  const auto rendered = Read(song);
  EXPECT_EQ(rendered.getNumSamples(), 2 * kBeatSamples);
  ExpectSame(rendered, Live(job, {&live}, 2 * kBeatSamples, 64));
}

TEST_F(RenderTest, SilenceBeforeTheEndIsPartOfIt) {
  const Job job{.tracks = Tracks({{{12 * kBeat, kBeat, 60, 100}}}),
                .outputs = {{song}},
                .to = 13 * kBeat,
                .rings = true};
  Tone tone;
  ASSERT_TRUE(Render(job, {&tone}, board).wasOk());
  EXPECT_FLOAT_EQ(Read(song).getMagnitude(12 * kBeatSamples, 1), 0.25f);
}

TEST_F(RenderTest, NothingIsLeftOfALongerFileInItsPlace) {
  Tone tone;
  Job job{.tracks = Tracks({{}}), .outputs = {{song}}, .to = 4 * kBeat};
  ASSERT_TRUE(Render(job, {&tone}, board).wasOk());
  const auto before = song.getSize();
  job.to = kBeat;
  ASSERT_TRUE(Render(job, {&tone}, board).wasOk());
  EXPECT_LT(song.getSize(), before / 3);
}

TEST_F(RenderTest, EachTrackIsMixedAsItIsInTheSong) {
  Job job{.tracks = Tracks({{{0, kBeat, 60, 100}}, {{0, kBeat, 64, 100}}}),
          .outputs = {{song}, {one, 1}, {two, 2}},
          .to = kBeat};
  job.tracks[0].mix = {.volume = -6.0, .pan = -1.0};
  job.tracks[1].mix = {.volume = 6.0};
  Tone a, b, c, d;
  ASSERT_TRUE(Render(job, {&a, &b}, board).wasOk());
  EXPECT_NEAR(Read(one).getMagnitude(0, 0, kBeatSamples), 0.1253f, 1e-4f);
  EXPECT_EQ(Read(one).getMagnitude(1, 0, kBeatSamples), 0.0f);
  EXPECT_NEAR(Read(two).getMagnitude(0, 0, kBeatSamples), 0.4988f, 1e-4f);
  job.tracks[1].mix.mute = true;
  ASSERT_TRUE(Render(job, {&c, &d}, board).wasOk());
  ExpectSame(Read(song), Read(one));
}

// The files of the tracks are for mixing it again.
TEST_F(RenderTest, TheSongIsMixedAndItsTracksAreNot) {
  Job job{.tracks = Tracks({{{0, kBeat, 60, 100}}}), .outputs = {{song}, {one, 1}}, .to = kBeat};
  job.mix = {.volume = -20.0};
  Tone a, b;
  ASSERT_TRUE(Render(job, {&a}, board).wasOk());
  const float whole = Read(one).getMagnitude(0, 0, kBeatSamples);
  EXPECT_NEAR(Read(song).getMagnitude(0, 0, kBeatSamples), whole * 0.1f, 1e-4f);
  job.curves.volume = {{0, 0.0f}};
  ASSERT_TRUE(Render(job, {&b}, board).wasOk());
  ExpectSame(Read(song), Read(one));
}

TEST_F(RenderTest, RingsOutAndThenEnds) {
  const Job job{
      .tracks = Tracks({{{0, kBeat, 60, 100}}}), .outputs = {{song}}, .to = kBeat, .rings = true};
  Tone tone(0.9999);  // Quiet after 78,000 samples.
  ASSERT_TRUE(Render(job, {&tone}, board).wasOk());
  const auto rendered = Read(song);
  const int ends = kBeatSamples + static_cast<int>(std::log(kQuiet / 0.25) / std::log(0.9999));
  EXPECT_NEAR(rendered.getNumSamples(), ends + kQuietFor * kRate, 2 * kRenderBlock);
}

TEST_F(RenderTest, OneThatNeverFallsSilentFadesOut) {
  const Job job{
      .tracks = Tracks({{{0, kBeat, 60, 100}}}), .outputs = {{song}}, .to = kBeat, .rings = true};
  Tone tone(1.0), live(1.0);
  ASSERT_TRUE(Render(job, {&tone}, board).wasOk());
  const auto rendered = Read(song);
  const int length = kBeatSamples + 30 * static_cast<int>(kRate);
  ASSERT_EQ(rendered.getNumSamples(), length);
  const auto played = Live(job, {&live}, length, 64);
  const int second = static_cast<int>(kRate);
  for (int i = 0; i < length - second - kRenderBlock; i += 97)
    ASSERT_EQ(rendered.getSample(0, i), played.getSample(0, i)) << i;
  EXPECT_NEAR(rendered.getMagnitude(length - second / 2 - 500, 1000), 0.125f, 0.01f);
  EXPECT_LT(rendered.getMagnitude(length - 100, 100), 0.001f);
}

TEST_F(RenderTest, TheFilesOfItsTracksAddUpToTheSong) {
  const Job job{.tracks = Tracks({{{0, kBeat, 60, 100}}, {{kBeat, kBeat, 67, 100}}}),
                .outputs = {{song}},
                .to = 2 * kBeat,
                .rings = true};
  Tone a(0.9999), b(0.99);
  ASSERT_TRUE(Render(job, {&a, &b}, board).wasOk());
  const auto of_all = Read(song);
  // As the app asks for them, apart.
  auto tracks = job;
  tracks.outputs = {{one, 1}, {two, 2}};
  Tone c(0.9999), d(0.99);
  ASSERT_TRUE(Render(tracks, {&c, &d}, board).wasOk());
  auto sum = Read(one);
  const auto theirs = Read(two);
  EXPECT_GT(sum.getMagnitude(0, kBeatSamples), 0.2f);
  EXPECT_EQ(theirs.getMagnitude(0, kBeatSamples), 0.0f);
  ASSERT_EQ(sum.getNumSamples(), theirs.getNumSamples());
  for (int side = 0; side < 2; ++side) sum.addFrom(side, 0, theirs, side, 0, sum.getNumSamples());
  ExpectSame(sum, of_all);
}

// Each export ends once what it writes has fallen silent, and two are louder than one.
TEST_F(RenderTest, TracksThatRingTogetherAddUpToAllButTheEndOfTheSong) {
  Job job{.tracks = Tracks({{{0, kBeat, 60, 100}}, {{0, kBeat, 60, 100}}}),
          .outputs = {{song}},
          .to = kBeat,
          .rings = true};
  Tone a(0.9999), b(0.9999);
  ASSERT_TRUE(Render(job, {&a, &b}, board).wasOk());
  job.outputs = {{one, 1}, {two, 2}};
  ASSERT_TRUE(Render(job, {&a, &b}, board).wasOk());
  auto rest = Read(song);
  const int whole = rest.getNumSamples(), shared = Read(one).getNumSamples();
  ASSERT_GT(whole, shared);
  for (const auto& file : {one, two})
    for (int side = 0; side < 2; ++side) rest.addFrom(side, 0, Read(file), side, 0, shared, -1.0f);
  EXPECT_EQ(rest.getMagnitude(0, shared), 0.0f);
  EXPECT_LT(rest.getMagnitude(shared, whole - shared), 1e-4f);
}

// Each as late as its way there makes it.
TEST_F(RenderTest, TheFilesOfTracksAndBusesAddUpToWhereTheyGo) {
  const auto file = [&](const char* name) { return folder.getChildFile(name); };
  Job job{.tracks = Tracks({{{0, kBeat, 60, 100}}, {{0, kBeat, 67, 100}}, {{0, kBeat, 72, 100}}}),
          .outputs = {{song}},
          .to = 2 * kBeat};
  job.tracks[0].out = {-1};
  job.tracks[0].effects = {{}};
  job.tracks[1].out = {-1};
  job.tracks[1].sends = {{-2, 0.5f}};
  job.tracks[2].sends = {{-2}};
  job.buses = {{.mix = {.volume = -3.0, .pan = 0.2}, .effects = {{}}}, {.effects = {{}}}};
  Tone a(0.999), b(0.999), c(0.999);
  Late first(100), of_group(3000), of_return(500);
  const std::vector<juce::AudioProcessor*> plugins{&a, &b, &c, &first, &of_group, &of_return};
  ASSERT_TRUE(Render(job, plugins, board).wasOk());
  auto outside = job, inside = job;
  outside.outputs = {{file("3"), 3}, {file("group"), -1}, {file("return"), -2}};
  inside.outputs = {{file("1"), 1}, {file("2"), 2}};
  ASSERT_TRUE(Render(outside, plugins, board).wasOk());
  ASSERT_TRUE(Render(inside, plugins, board).wasOk());
  const auto expect_sum = [&](juce::AudioBuffer<float> whole, const std::vector<juce::File>& of,
                              std::array<float, 2> gains) {
    ASSERT_EQ(whole.getNumSamples(), 2 * kBeatSamples);
    ASSERT_GT(whole.getMagnitude(0, 100), 0.05f);  // It begins in time.
    for (int c = 0; c < 2; ++c) {
      whole.applyGain(c, 0, whole.getNumSamples(), 1.0f / gains[static_cast<size_t>(c)]);
      for (const auto& each : of) whole.addFrom(c, 0, Read(each), c, 0, whole.getNumSamples(), -1);
    }
    EXPECT_LT(whole.getMagnitude(0, whole.getNumSamples()), 1e-6f);
  };
  expect_sum(Read(song), {file("3"), file("group"), file("return")}, {1.0f, 1.0f});
  auto gains = job.buses[0].mix.Gains();
  for (auto& gain : gains) gain /= 2;  // By its effect.
  expect_sum(Read(file("group")), {file("1"), file("2")}, gains);
}

TEST_F(RenderTest, AMutedTrackIsHeardByASidechain) {
  Job job{.tracks = Tracks({{{0, kBeat, 60, 100}}, {{0, 2 * kBeat, 60, 100}}}),
          .outputs = {{song}},
          .to = 2 * kBeat};
  job.tracks[0].mix.mute = true;
  job.tracks[1].effects = {{{}, {}, 1}};
  class Minus final : public testing::Instrument {
   public:
    Minus()
        : Instrument(BusesProperties()
                         .withInput("In", juce::AudioChannelSet::stereo())
                         .withInput("Sidechain", juce::AudioChannelSet::stereo())
                         .withOutput("Out", juce::AudioChannelSet::stereo())) {}
    void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer&) override {
      for (int c = 0; c < 2; ++c) audio.addFrom(c, 0, audio, c + 2, 0, audio.getNumSamples(), -1);
    }
  } minus;
  Tone kick, bass;
  ASSERT_TRUE(Render(job, {&kick, &bass, &minus}, board).wasOk());
  const auto audio = Read(song);
  EXPECT_EQ(audio.getMagnitude(0, kBeatSamples), 0.0f);
  EXPECT_GT(audio.getMagnitude(kBeatSamples, kBeatSamples), 0.2f);
}

TEST_F(RenderTest, TracksFadeOutAsTheSongDoes) {
  const Job job{.tracks = Tracks({{{0, kBeat, 60, 100}}, {{0, kBeat, 67, 100}}}),
                .outputs = {{song}, {one, 1}, {two, 2}},
                .to = kBeat,
                .rings = true};
  Tone a(1.0), b(1.0);
  ASSERT_TRUE(Render(job, {&a, &b}, board).wasOk());
  auto rest = Read(song);
  const int whole = rest.getNumSamples();
  for (const auto& file : {one, two}) {
    const auto track = Read(file);
    EXPECT_LT(track.getMagnitude(whole - 100, 100), 0.001f);
    for (int side = 0; side < 2; ++side) rest.addFrom(side, 0, track, side, 0, whole, -1.0f);
  }
  EXPECT_LT(rest.getMagnitude(0, whole), 1e-6f);  // As each is rounded by itself.
}

TEST_F(RenderTest, ATrackThatAddsNothingGetsNoFile) {
  Job job{.tracks = Tracks({{{0, kBeat, 60, 100}}, {{0, kBeat, 60, 100}}}),
          .outputs = {{song}, {one, 1}, {two, 2}},
          .to = kBeat};
  Tone a, b;
  b.level = 0;
  ASSERT_TRUE(Render(job, {&a, &b}, board).wasOk());
  EXPECT_TRUE(one.exists());
  EXPECT_FALSE(two.exists());
  a.level = 0;
  ASSERT_TRUE(Render(job, {&a, &b}, board).wasOk());
  EXPECT_TRUE(song.exists());  // The song is what was asked for, even so.
  job.outputs = {{one, 1}, {two, 2}};
  EXPECT_EQ(Render(job, {&a, &b}, board).getErrorMessage(), "Nothing audible");
}

TEST_F(RenderTest, ThereIsNoFileOfATrackThatIsNotThere) {
  for (const int track : {-1, 2}) {
    const Job job{.tracks = Tracks({{}}), .outputs = {{song}, {one, track}}, .to = kBeat};
    Tone tone;
    EXPECT_EQ(Render(job, {&tone}, board).getErrorMessage(),
              "There is no track " + juce::String(track));
    EXPECT_FALSE(song.exists());
  }
}

TEST_F(RenderTest, DoesNotWaitForWhatIsInNoFile) {
  const Job job{.tracks = Tracks({{{0, kBeat, 60, 100}}, {{0, kBeat, 67, 100}}}),
                .outputs = {{two, 2}},
                .to = kBeat,
                .rings = true};
  Tone endless(1.0), tone(0.99);
  ASSERT_TRUE(Render(job, {&endless, &tone}, board).wasOk());
  EXPECT_LT(Read(two).getNumSamples(), kBeatSamples + 3 * static_cast<int>(kRate));
}

// As others can hear it in the mix.
TEST_F(RenderTest, ATrackPlaysOnceWhicheverFilesThereAre) {
  Job job{.tracks = Tracks({{{0, kBeat, 60, 100}}, {{0, kBeat, 67, 100}}}), .to = 2 * kBeat};
  for (const auto& outputs :
       {std::vector<Job::Output>{{song}}, {{one, 1}}, {{song}, {one, 1}, {two, 2}}}) {
    job.outputs = outputs;
    Tone a, b;
    ASSERT_TRUE(Render(job, {&a, &b}, board).wasOk());
    EXPECT_EQ(a.played, 2 * kBeatSamples);
    EXPECT_EQ(b.played, 2 * kBeatSamples);
  }
}

TEST_F(RenderTest, OnlyWhatIsWrittenCanBeTooLoud) {
  Job job{.tracks = Tracks({{{0, kBeat, 60, 100}}, {{0, kBeat, 60, 100}}}),
          .outputs = {{one, 1}, {two, 2}},
          .to = kBeat};
  Tone a, b;
  a.level = 0.75, b.level = 0.5;
  ASSERT_TRUE(Render(job, {&a, &b}, board).wasOk());
  EXPECT_FLOAT_EQ(board.peak, 0.75f);
  job.outputs.push_back({song});
  ASSERT_TRUE(Render(job, {&a, &b}, board).wasOk());
  EXPECT_FLOAT_EQ(board.peak, 1.25f);
}

TEST_F(RenderTest, NeitherLoopsNorClicks) {
  const Job job{.tracks = Tracks({{}}),
                .outputs = {{song}},
                .timeline = {.loop = Loop{0, kBeat}, .metronome = true},
                .to = 4 * kBeat};
  Tone tone;
  ASSERT_TRUE(Render(job, {&tone}, board).wasOk());
  const auto rendered = Read(song);
  EXPECT_EQ(rendered.getNumSamples(), 4 * kBeatSamples);
  EXPECT_EQ(rendered.getMagnitude(0, rendered.getNumSamples()), 0.0f);
  EXPECT_NEAR(board.position, 4 * kBeat, 0.1);
}

TEST_F(RenderTest, KeepsWhatIsTooLoudAndSaysSo) {
  const Job job{.tracks = Tracks({{{0, kBeat, 60, 100}}}), .outputs = {{song}}, .to = kBeat};
  Tone tone;
  tone.level = 3.0;
  ASSERT_TRUE(Render(job, {&tone}, board).wasOk());
  EXPECT_FLOAT_EQ(Read(song).getMagnitude(0, kBeatSamples), 3.0f);
  EXPECT_FLOAT_EQ(board.peak, 3.0f);
}

// As one may ask on a timer of its own.
TEST_F(RenderTest, NoPluginAsksWhereASongIsThatHasGone) {
  Tone tone;
  Job job{.tracks = Tracks({{}}), .outputs = {{song}}, .to = kBeat};
  ASSERT_TRUE(Render(job, {&tone}, board).wasOk());
  EXPECT_EQ(tone.getPlayHead(), nullptr);
}

TEST_F(RenderTest, SaysWhenItCannotWrite) {
  Tone tone;
  Job job{.tracks = Tracks({{}}), .outputs = {{juce::File("/nonexistent/Song.wav")}}, .to = kBeat};
  EXPECT_TRUE(Render(job, {&tone}, board).getErrorMessage().contains("/nonexistent/Song.wav"));
  job.outputs[0].file = juce::File("/dev/full");
  EXPECT_TRUE(Render(job, {&tone}, board).failed());
  job.to = 1;  // Which fits in what waits to be written.
  EXPECT_TRUE(Render(job, {&tone}, board).failed());
}

// Then the last write is cut short, and nothing after it goes wrong.
TEST_F(RenderTest, SaysWhenOnlyItsVeryEndHasNoRoom) {
  Tone tone;
  const Job job{.tracks = Tracks({{}}), .outputs = {{song}}, .to = kBeat};
  ASSERT_TRUE(Render(job, {&tone}, board).wasOk());
  rlimit before;
  getrlimit(RLIMIT_FSIZE, &before);
  const auto handler = std::signal(SIGXFSZ, SIG_IGN);
  const rlimit less{static_cast<rlim_t>(song.getSize() - 100), before.rlim_max};
  setrlimit(RLIMIT_FSIZE, &less);
  const auto how = Render(job, {&tone}, board);
  setrlimit(RLIMIT_FSIZE, &before);
  std::signal(SIGXFSZ, handler);
  EXPECT_TRUE(how.failed());
}

}  // namespace
}  // namespace engine
