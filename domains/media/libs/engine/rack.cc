#include "domains/media/libs/engine/rack.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iterator>
#include <limits>
#include <numbers>
#include <thread>
#include <utility>

#include "domains/media/libs/engine/loader.h"

namespace engine {
namespace {

// In seconds. A gain takes the first to change by 1, and none is above 2.
constexpr double kFade = 0.01, kClick = 0.03;

// The app may take the last one at any moment.
void Raise(std::atomic<float>& peak, float to) {
  float last = peak;
  while (to > last && !peak.compare_exchange_weak(last, to)) {
  }
}

double InBeats(double ticks) { return ticks / static_cast<double>(kTicksPerBeat); }

}  // namespace

struct Rack::Unit {
  int number;
  juce::AudioProcessor& plugin;
  juce::AudioBuffer<float> audio = {};
  // What came from outside for all of what is asked for at once, and all for the part that plays
  // now.
  juce::MidiBuffer midi = {}, now = {};
  NotePlayer player = {};
  int edit = 0;                     // The last that `player` followed.
  std::array<float, 2> gains = {};  // As it sounds now, on its way to those of its Part.
  std::atomic<bool> leaves = false, gone = false;

  void MakeRoom(int block) {
    audio.setSize(std::max(plugin.getTotalNumInputChannels(), plugin.getTotalNumOutputChannels()),
                  block);
    midi.ensureSize(NotePlayer::kRoom);
    now.ensureSize(NotePlayer::kRoom);
  }
};

Rack::Rack(Board& board) : board_(board) {
  Change([](Plan& plan) {
    plan.tempo = std::make_shared<const TempoMap>();
    plan.meters = std::make_shared<const MeterMap>();
  });
}

Rack::~Rack() = default;

void Rack::Prepare(double rate, int block, int delay) {
  {
    const std::scoped_lock lock(changing_);
    clock_.Retime(*owned_->tempo, rate);
  }
  if (const auto left = begins_ - asked_; left > 0) {
    begins_ = asked_ + std::llround(static_cast<double>(left) * rate / rate_);
    count_ = std::llround(static_cast<double>(count_) * rate / rate_);
  }
  rate_ = rate;
  block_ = block;
  delay_ = delay;
  {
    const std::scoped_lock lock(sending_);
    waiting_.reset();
  }
  last_.reset();
  click_ = std::numeric_limits<int>::max();
  for (const auto& [number, unit] : all_) {
    const Running running(board_.message, number);
    unit->plugin.releaseResources();
    engine::Prepare(unit->plugin, rate, block);
    unit->MakeRoom(block);
    unit->player.Forget();
    unit->midi.clear();
    unit->midi.addEvent(juce::MidiMessage::allNotesOff(1), 0);
    // Each on its own too, as a plug-in may not know the message for all of them.
    unit->midi.addEvent(juce::MidiMessage::controllerEvent(1, 64, 0), 0);
    unit->midi.addEvent(juce::MidiMessage::controllerEvent(1, 1, 0), 0);
    unit->midi.addEvent(juce::MidiMessage::pitchWheel(1, 8192), 0);
    unit->midi.addEvent(juce::MidiMessage::allControllersOff(1), 0);
  }
}

void Rack::Add(int number, juce::AudioProcessor& plugin) {
  auto unit = std::unique_ptr<Unit>(new Unit{.number = number, .plugin = plugin});
  unit->MakeRoom(block_);
  plugin.setPlayHead(&place_);
  const std::scoped_lock lock(changing_);
  unit->gains = mixes_[number].Gains();
  Change([&](Plan& plan) {
    Compile(plan.parts.emplace_back(unit.get(), nullptr, 0, unit->gains), *plan.tempo);
  });
  all_[number] = std::move(unit);
}

void Rack::Remove(int number) {
  const auto unit = all_.find(number);
  if (unit != all_.end() && plays_) {
    unit->second->leaves = true;
    // Two blocks and the fade, unless a plug-in is slow. If the output has stopped asking, only the
    // first to go waits for it.
    const auto end = std::chrono::steady_clock::now() +
                     std::chrono::duration<double>(2 * kFade + 0.05 + 3 * block_ / rate_);
    plays_ = false;
    while (!unit->second->gone && std::chrono::steady_clock::now() < end)
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  {
    const std::scoped_lock lock(changing_);
    notes_.erase(number);
    mixes_.erase(number);
    if (unit == all_.end()) return;
    Change([&](Plan& plan) {
      std::erase_if(plan.parts, [&](const auto& part) { return part.unit == unit->second.get(); });
    });
  }
  // What the audio thread takes up after this one hasn't got it.
  const Plan* const last = in_use_;
  while (last != nullptr && in_use_ == last)
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  unit->second->plugin.setPlayHead(nullptr);
  all_.erase(unit);
}

void Rack::SetNotes(int number, std::vector<Note> notes) {
  const std::scoped_lock lock(changing_);
  notes_[number] = std::move(notes);
  Change([&](Plan& plan) {
    for (auto& part : plan.parts)
      if (part.unit->number == number) Compile(part, *plan.tempo);
  });
}

void Rack::SetMix(int number, const Mix& mix) {
  const std::scoped_lock lock(changing_);
  mixes_[number] = mix;
  Change([&](Plan& plan) {
    for (auto& part : plan.parts)
      if (part.unit->number == number) part.gains = mix.Gains();
  });
}

void Rack::SetTimeline(const Timeline& timeline) {
  const std::scoped_lock lock(changing_);
  Change([&](Plan& plan) {
    if (timeline.tempo != timeline_.tempo) {
      plan.tempo = std::make_shared<const TempoMap>(timeline.tempo);
      ++plan.tempo_edit;
      for (auto& part : plan.parts) Compile(part, *plan.tempo);
    }
    if (timeline.meters != timeline_.meters)
      plan.meters = std::make_shared<const MeterMap>(timeline.meters);
    plan.metronome = timeline.metronome;
    plan.loop = timeline.loop;
    if (!plan.loop) return;
    plan.loop->start = std::max(plan.loop->start, Tick{0});
    if (plan.loop->end - plan.loop->start < kShortestLoop) return plan.loop.reset();
    plan.loop_start = plan.tempo->SecondsAt(static_cast<double>(plan.loop->start));
    plan.loop_end = plan.tempo->SecondsAt(static_cast<double>(plan.loop->end));
  });
  timeline_ = timeline;
}

void Rack::PlaySong(double from, bool count_in) {
  const std::scoped_lock lock(changing_);
  Change([&](Plan& plan) {
    plan.playing = true;
    plan.from = std::max(from, 0.0);
    plan.count_in = count_in;
    ++plan.start;
    ++plan.told;
  });
}

void Rack::StopSong() {
  const std::scoped_lock lock(changing_);
  Change([](Plan& plan) {
    plan.playing = false;
    ++plan.told;
  });
}

void Rack::Compile(Plan::Part& part, const TempoMap& tempo) {
  part.cues = std::make_shared<const Cues>(engine::Compile(notes_[part.unit->number], tempo));
  part.edit = ++edits_;
}

void Rack::Change(const std::function<void(Plan&)>& change) {
  auto plan = owned_ == nullptr ? std::make_unique<Plan>() : std::make_unique<Plan>(*owned_);
  change(*plan);
  plan_ = plan.get();
  if (owned_ != nullptr) old_.push_back(std::move(owned_));
  owned_ = std::move(plan);
  std::erase_if(old_, [&](const auto& old) { return in_use_ != old.get(); });
}

void Rack::Send(int number, const juce::MidiMessage& message) {
  const int size = message.getRawDataSize();
  if (size > static_cast<int>(Event().data.size())) return;
  Event event{number, size, message.getTimeStamp(), {}};
  std::copy_n(message.getRawData(), size, event.data.begin());
  const std::scoped_lock lock(sending_);
  waiting_.write(1).forEach([&](int i) { events_[static_cast<size_t>(i)] = event; });
}

void Rack::Play(float* const* out, int channels, int samples, double now,
                std::span<const Tap> taps) {
  const juce::ScopedNoDenormals no_denormals;
  // Said to be in use before it is known to be the latest, so Change can't miss it.
  const Plan* plan;
  do {
    plan = plan_;
    in_use_ = plan;
  } while (plan != plan_);
  plays_ = true;
  Follow(*plan);

  int at = 0;  // Never back, so that no key is let go before it is pressed.
  waiting_.read(waiting_.getNumReady()).forEach([&](int i) {
    const auto& event = events_[static_cast<size_t>(i)];
    Capture(*plan, event.number, event.time, event.data);
    if (last_)
      at = static_cast<int>(std::clamp((event.time - *last_) * rate_, static_cast<double>(at),
                                       std::max(0.0, samples - 1.0)));
    for (const auto& [unit, cues, edit, gains] : plan->parts)
      if (unit->number == event.number) unit->midi.addEvent(event.data.data(), event.size, at);
  });
  last_ = now;
  last_asked_ = asked_;
  for (int start = 0; start < samples;) {
    const auto left = LeftOfLoop(*plan);
    if (left == 0) {
      GoRound(*plan);
      continue;
    }
    const auto [bpm, lasts] = TempoNow(*plan);
    const bool runs = Runs(*plan);
    const auto count = plan->playing && !runs ? begins_ - asked_ : lasts;
    const int length = static_cast<int>(std::min(
        {std::int64_t{block_}, std::int64_t{samples - start}, lasts, count, left.value_or(lasts)}));
    place_.info.setBpm(bpm);
    PlayBlock(*plan, out, channels, start, length, taps);
    PlayClicks(*plan, out, channels, start, length);
    if (runs) {
      const double tick = clock_.tick();
      clock_.Advance(*plan->tempo, length);
      const double end = left == length ? static_cast<double>(plan->loop->end) : clock_.tick();
      Keep({asked_, length, tick, end, pass_, told_});
    }
    asked_ += length;
    if (left == length) GoRound(*plan);
    start += length;
  }
  board_.position = clock_.tick();
  board_.pass = pass_;
  const auto left = plan->playing ? begins_ - asked_ : 0;
  board_.count = left > 0 ? static_cast<int>((left * count_beats_ + count_ - 1) / count_) : 0;
  // After that, as the app takes the position for an answer once it has been told.
  board_.told = plan->told;
  for (const auto& part : plan->parts) part.unit->midi.clear();
  in_use_ = nullptr;

  float peak = 0.0f;
  for (int c = 0; c < channels; ++c) {
    const auto range = juce::FloatVectorOperations::findMinAndMax(out[c], samples);
    peak = std::max({peak, -range.getStart(), range.getEnd()});
  }
  Raise(board_.peak, peak);
}

void Rack::Follow(const Plan& plan) {
  if (std::exchange(told_, plan.told) != plan.told) cut_ = true;
  if (std::exchange(start_, plan.start) != plan.start) {
    clock_.Start(*plan.tempo, plan.from);
    jumped_ = true;
    pass_ = 0;
    begins_ = asked_;
    if (plan.count_in) {
      const auto& meter = plan.meters->At(static_cast<Tick>(plan.from));
      const auto bar = static_cast<double>(meter.beats * MeterMap::TicksPerBeat(meter));
      const double beats = bar / static_cast<double>(kTicksPerBeat);
      count_beats_ = meter.beats;
      count_ = std::llround(beats * 60.0 / TempoNow(plan).first * rate_);
      begins_ += count_;
    }
  } else if (tempo_edit_ != plan.tempo_edit) {
    clock_.Retime(*plan.tempo, rate_);
  }
  tempo_edit_ = plan.tempo_edit;
}

void Rack::Capture(const Plan& plan, int number, double time,
                   const std::array<juce::uint8, 3>& data) {
  if (!last_) return;
  // Nothing after what was asked for has been heard, however late the next block is.
  const double heard = std::min(static_cast<double>(last_asked_) + (time - *last_) * rate_,
                                static_cast<double>(asked_)) -
                       delay_;
  const auto kept = std::min(keeps_, static_cast<std::int64_t>(kept_.size()));
  for (std::int64_t i = 1; i <= kept; ++i) {
    const auto& each = kept_[static_cast<size_t>(keeps_ - i) % kept_.size()];
    const double into = (heard - static_cast<double>(each.at)) / each.length;
    if (into < 0) continue;
    if (into > 1) break;
    board_.played.Add(
        {each.tick + into * (each.end - each.tick), each.pass, number, each.told, data});
    return;
  }
  const double early = (static_cast<double>(begins_) - heard) / rate_;
  if (plan.playing && early >= 0 && early <= kEarly)
    board_.played.Add({plan.from, 0, number, told_, data});
}

void Rack::PlayClicks(const Plan& plan, float* const* out, int channels, int start, int samples) {
  const int lasts = static_cast<int>(kClick * rate_);
  int from = 0;
  // What sounds, up to `end`.
  const auto play = [&](int end) {
    for (; from < end && click_ < lasts; ++from, ++click_) {
      const double fades = 1.0 - static_cast<double>(click_) / lasts;
      const auto level = static_cast<float>(0.4 * fades * fades * std::sin(click_ * click_step_));
      for (int c = 0; c < std::min(channels, 2); ++c) out[c][start + from] += level;
    }
    from = end;
  };
  const auto click = [&](bool first, std::int64_t at) {
    play(static_cast<int>(at));
    click_ = 0;
    click_step_ = 2 * std::numbers::pi * (first ? 1760.0 : 880.0) / rate_;
  };
  if (plan.playing && !Runs(plan)) {
    for (int beat = 0; beat < count_beats_; ++beat) {
      const auto at = begins_ - asked_ - count_ * (count_beats_ - beat) / count_beats_;
      if (at >= 0 && at < samples) click(beat == 0, at);
    }
  } else if (plan.playing && plan.metronome) {
    // From one that has surely played, as the place is rounded.
    for (auto beat = plan.meters->Next(static_cast<Tick>(clock_.tick()) - 1);;
         beat = plan.meters->Next(beat.at + 1)) {
      const double seconds = plan.tempo->SecondsAt(static_cast<double>(beat.at));
      if (clock_.IsPast(beat.at, seconds)) continue;
      const auto at = clock_.SampleOf(seconds) - clock_.played();
      if (at >= samples) break;
      click(beat.first, at);
    }
  }
  play(samples);
}

std::optional<std::int64_t> Rack::LeftOfLoop(const Plan& plan) const {
  if (!Runs(plan) || !plan.loop || clock_.tick() >= static_cast<double>(plan.loop->end))
    return std::nullopt;
  return std::max<std::int64_t>(0, clock_.SampleOf(plan.loop_end) - clock_.played());
}

std::pair<double, std::int64_t> Rack::TempoNow(const Plan& plan) const {
  const auto& all = plan.tempo->stretches();
  const auto next = std::partition_point(all.begin() + 1, all.end(), [&](const auto& stretch) {
    return clock_.SampleOf(stretch.seconds) <= clock_.played();
  });
  return {std::prev(next)->bpm, Runs(plan) && next != all.end()
                                    ? clock_.SampleOf(next->seconds) - clock_.played()
                                    : std::numeric_limits<std::int64_t>::max()};
}

void Rack::GoRound(const Plan& plan) {
  clock_.Wrap(plan.loop_end, plan.loop_start, plan.loop->start);
  cut_ = jumped_ = true;
  ++pass_;
}

void Rack::PlayBlock(const Plan& plan, float* const* out, int channels, int start, int samples,
                     std::span<const Tap> taps) {
  const bool runs = Runs(plan);
  place_.info.setIsPlaying(runs);
  place_.info.setIsLooping(plan.loop.has_value());
  place_.info.setLoopPoints(plan.loop ? juce::makeOptional(juce::AudioPlayHead::LoopPoints{
                                            InBeats(static_cast<double>(plan.loop->start)),
                                            InBeats(static_cast<double>(plan.loop->end))})
                                      : juce::nullopt);
  place_.info.setPpqPosition(InBeats(clock_.tick()));
  place_.info.setTimeInSeconds(clock_.seconds());
  place_.info.setTimeInSamples(std::llround(clock_.seconds() * rate_));

  const auto clear = [&](float* const* to) {
    for (int c = 0; c < channels; ++c) juce::FloatVectorOperations::clear(to[c] + start, samples);
  };
  clear(out);
  for (const auto& tap : taps) clear(tap.out);
  const float most = static_cast<float>(samples / (kFade * rate_));
  for (const auto& [unit, cues, edit, gains] : plan.parts) {
    juce::AudioBuffer<float> audio(unit->audio.getArrayOfWritePointers(),
                                   unit->audio.getNumChannels(), samples);
    audio.clear();
    unit->now.clear();
    unit->now.ensureSize(NotePlayer::kRoom);  // JUCE may have given it to the plug-in for another.
    const bool edited = std::exchange(unit->edit, edit) != edit;
    if (cut_) unit->player.LetGo(unit->now);
    if (runs && edited) unit->player.Follow(*cues, clock_, unit->now);
    // After what those end, so that a key that is pressed now sounds.
    unit->now.addEvents(unit->midi, start, samples, -start);
    if (runs && jumped_) unit->player.Hold(*cues, clock_, unit->now);
    if (runs) unit->player.Play(*cues, clock_, samples, unit->now);
    {
      const Running running(board_.audio, unit->number);
      unit->plugin.processBlock(audio, unit->now);
    }
    const bool leaves = unit->leaves;
    const int sides = std::min(2, unit->plugin.getTotalNumOutputChannels());
    float peak = 0.0f;
    for (int c = 0; c < 2; ++c) {
      float& gain = unit->gains[static_cast<size_t>(c)];
      // One output has the louder, so that pan loses nothing there.
      const float full =
          channels == 1 ? std::max(gains[0], gains[1]) : gains[static_cast<size_t>(c)];
      const float last = gain, wanted = leaves ? 0.0f : full;
      gain = std::clamp(wanted, last - most, last + most);
      if (sides == 0 || c >= channels) continue;
      if (last == 0.0f && gain == 0.0f) continue;  // As nothing times infinity isn't nothing.
      const int side = std::min(c, sides - 1);
      peak = std::max(peak, std::max(last, gain) * audio.getMagnitude(side, 0, samples));
      const float* const from = audio.getReadPointer(side);
      const float each = (gain - last) / static_cast<float>(samples);
      const auto add = [&](float* const* to) {
        float* const into = to[c] + start;
        if (gain == last)
          return juce::FloatVectorOperations::addWithMultiply(into, from, gain, samples);
        for (int i = 0; i < samples; ++i)
          into[i] += from[i] * (last + each * static_cast<float>(i));
      };
      add(out);
      for (const auto& tap : taps)
        if (tap.number == unit->number) add(tap.out);
    }
    Raise(board_.PeakOf(unit->number), peak);
    if (leaves && unit->gains == std::array<float, 2>()) unit->gone = true;
  }
  cut_ = false;
  if (runs) jumped_ = false;
}

}  // namespace engine
