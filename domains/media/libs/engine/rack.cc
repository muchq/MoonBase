#include "domains/media/libs/engine/rack.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <iterator>
#include <limits>
#include <numbers>
#include <thread>
#include <tuple>
#include <utility>

#include "domains/media/libs/engine/loader.h"

namespace engine {
namespace {

// In seconds. A gain takes the first to change by 1, and none is above 2.
constexpr double kFade = 0.01, kClick = 0.03;
// Neither the tracks nor the mix wait for longer.
constexpr double kLatest = 1.0;

// The app may take the last one at any moment.
void Raise(std::atomic<float>& peak, float to) {
  float last = peak;
  while (to > last && !peak.compare_exchange_weak(last, to)) {
  }
}

float Loudest(const float* audio, int samples) {
  const auto range = juce::FloatVectorOperations::findMinAndMax(audio, samples);
  return std::max(-range.getStart(), range.getEnd());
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
  // Whoever changes the plan has these.
  bool is_effect = false;
  int late = 0;
  std::unique_ptr<Delay> line = {};
  float wet = 0.0f;  // How much of an effect is heard, and not what goes past it.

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
  {
    const std::scoped_lock lock(changing_);
    rate_ = rate;
  }
  block_ = block;
  delay_ = delay;
  fresh_ = true;
  bus_.setSize(2, block);
  past_.setSize(2, block);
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
  const std::scoped_lock lock(changing_);
  clicks_.reset();
  for (const auto& [number, unit] : all_) {
    unit->line.reset();
    unit->late = unit->plugin.getLatencySamples();
  }
  Change([](Plan&) {});
}

void Rack::Add(int number, juce::AudioProcessor& plugin) {
  auto unit = std::unique_ptr<Unit>(new Unit{.number = number, .plugin = plugin});
  unit->MakeRoom(block_);
  plugin.setPlayHead(&place_);
  unit->late = plugin.getLatencySamples();
  std::vector<Unit*> waiting;
  {
    const std::scoped_lock lock(changing_);
    unit->is_effect = std::ranges::any_of(chains_, [&](const auto& chain) {
      return std::ranges::find(chain.second.links, number, &Link::number) !=
             chain.second.links.end();
    });
    if (const auto chain = chains_.find(number); chain != chains_.end())
      for (const auto& link : chain->second.links)
        if (const auto effect = here_.find(link.number);
            effect != here_.end() && !Routed(*effect->second))
          waiting.push_back(effect->second);
  }
  // Or what rang as they last played would go on now.
  for (auto* const effect : waiting) {
    const Running running(board_.message, effect->number);
    effect->plugin.reset();
  }
  const std::scoped_lock lock(changing_);
  for (auto* const effect : waiting) effect->line.reset();
  here_[number] = unit.get();
  Change([&](Plan& plan) {
    if (unit->is_effect) return;
    unit->gains = mixes_[number].Gains();
    Compile(plan.parts.emplace_back(unit.get(), nullptr, 0, unit->gains), *plan.tempo);
  });
  all_[number] = std::move(unit);
}

void Rack::FadeOut(const std::vector<Unit*>& units) {
  for (auto* const unit : units) {
    unit->gone = false;
    unit->leaves = true;
  }
  if (units.empty() || !plays_) return;
  // Two blocks, the fade, and an effect's way back to no delay, unless a plug-in is slow. If the
  // output has stopped asking, only the first to go waits for it.
  const auto end = std::chrono::steady_clock::now() +
                   std::chrono::duration<double>(4 * kFade + 0.05 + 4 * block_ / rate_);
  plays_ = false;
  while (!std::ranges::all_of(units, [](const auto* unit) { return unit->gone.load(); }) &&
         std::chrono::steady_clock::now() < end)
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
}

void Rack::LeaveOld() const {
  const Plan* const last = in_use_;
  while (last != nullptr && in_use_ == last)
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
}

bool Rack::Routed(const Unit& unit) const {
  const auto has = [&](const auto& effects) {
    return std::ranges::find(effects, &unit, &Plan::Effect::unit) != effects.end();
  };
  return has(owned_->effects) || std::ranges::any_of(owned_->parts, [&](const auto& part) {
           return part.unit == &unit || has(part.effects);
         });
}

void Rack::Remove(int number) {
  const auto unit = all_.find(number);
  bool routed = false;
  if (unit != all_.end()) {
    const std::scoped_lock lock(changing_);
    routed = Routed(*unit->second);
  }
  if (routed) FadeOut({unit->second.get()});
  {
    const std::scoped_lock lock(changing_);
    notes_.erase(number);
    mixes_.erase(number);
    if (unit == all_.end()) return;
    here_.erase(number);
    Change([&](Plan& plan) {
      std::erase_if(plan.parts, [&](const auto& part) { return part.unit == unit->second.get(); });
    });
  }
  LeaveOld();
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

void Rack::SetChains(const Chains& chains) {
  std::vector<Unit*> moving;
  {
    const std::scoped_lock lock(changing_);
    for (const auto& [owner, chain] : chains_) {
      std::vector<int> last, next;
      for (const auto& link : chain.links) last.push_back(link.number);
      if (const auto now = chains.find(owner); now != chains.end())
        for (const auto& link : now->second.links) next.push_back(link.number);
      const auto in = [](const std::vector<int>& all) {
        return [&](int number) { return std::ranges::find(all, number) != all.end(); };
      };
      auto left = last, right = next;  // Of those in both.
      std::erase_if(left, std::not_fn(in(next)));
      std::erase_if(right, std::not_fn(in(last)));
      for (const int number : last)
        if (const auto unit = here_.find(number);
            unit != here_.end() && (left != right || !in(next)(number)) && Routed(*unit->second))
          moving.push_back(unit->second);
    }
  }
  FadeOut(moving);
  {
    const std::scoped_lock lock(changing_);
    chains_ = chains;
    Change([](Plan&) {});
  }
  if (moving.empty()) return;
  LeaveOld();
  for (auto* const unit : moving) unit->leaves = unit->gone = false;
}

void Rack::FollowLatency() {
  const std::scoped_lock lock(changing_);
  bool changed = false;
  for (const auto& [number, unit] : here_) {
    const int late = unit->plugin.getLatencySamples();
    changed |= std::exchange(unit->late, late) != late;
  }
  if (changed) Change([](Plan&) {});
}

Rack::Latency Rack::latency() {
  const std::scoped_lock lock(changing_);
  return owned_->latency;
}

int Rack::Latest() const { return static_cast<int>(kLatest * rate_); }

std::unique_ptr<Delay> Rack::MakeDelay(int most) const {
  return std::make_unique<Delay>(most, static_cast<int>(kFade * rate_));
}

std::pair<std::vector<Rack::Plan::Effect>, int> Rack::Find(const Chain& chain) {
  std::vector<Plan::Effect> effects;
  int late = 0;
  for (const auto& link : chain.links) {
    const auto found = here_.find(link.number);
    if (found == here_.end()) continue;
    auto& unit = *found->second;
    if (unit.late > 0 && !unit.line) unit.line = MakeDelay(Latest());
    effects.push_back({&unit, link.on, unit.late, unit.line.get()});
    late += unit.late;
  }
  return {std::move(effects), late};
}

void Rack::Route(Plan& plan) {
  const auto chain_of = [&](int owner) {
    const auto found = chains_.find(owner);
    return found == chains_.end() ? Chain() : found->second;
  };
  const auto mix = chain_of(kMix);
  std::tie(plan.effects, plan.latency.mix) = Find(mix);
  plan.latency.mix = std::min(plan.latency.mix, Latest());
  plan.silent = mix.silent;
  plan.latency.tracks = 0;
  for (auto& part : plan.parts) {
    const auto chain = chain_of(part.unit->number);
    std::tie(part.effects, part.late) = Find(chain);
    part.silent = chain.silent;
    part.late += part.unit->late;
    plan.latency.tracks = std::max(plan.latency.tracks, part.late);
  }
  plan.latency.tracks = std::min(plan.latency.tracks, Latest());
  for (auto& part : plan.parts) {
    part.late = std::min(part.late, plan.latency.tracks);
    auto& line = part.unit->line;
    if (part.late < plan.latency.tracks && !line) line = MakeDelay(Latest());
    part.line = line.get();
  }
  if (plan.latency.tracks + plan.latency.mix > 0 && !clicks_) clicks_ = MakeDelay(2 * Latest());
  plan.clicks = clicks_.get();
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
  Route(*plan);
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
    for (const auto& part : plan->parts)
      if (part.unit->number == event.number)
        part.unit->midi.addEvent(event.data.data(), event.size, at);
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
    if (plan->clicks == nullptr) {
      PlayClicks(*plan, out, channels, start, length);
    } else {  // As late as what they go with.
      bus_.clear();
      auto* const* const both = bus_.getArrayOfWritePointers();
      PlayClicks(*plan, both, 2, 0, length);
      plan->clicks->Play(both, both, length, plan->latency.tracks + plan->latency.mix, fresh_);
      for (int c = 0; c < std::min(channels, 2); ++c)
        juce::FloatVectorOperations::add(out[c] + start, both[c], length);
    }
    fresh_ = false;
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
  for (int c = 0; c < channels; ++c) peak = std::max(peak, Loudest(out[c], samples));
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
                       delay_ - plan.latency.tracks - plan.latency.mix;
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
  for (const auto& part : plan.parts) {
    const auto& [unit, cues, edit, gains, silent, effects, late, line] = part;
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
    int sides = std::min(2, unit->plugin.getTotalNumOutputChannels());
    const float* const* own = audio.getArrayOfReadPointers();
    if (!effects.empty() || line != nullptr) {
      auto* const* const both = bus_.getArrayOfWritePointers();
      for (int c = 0; c < 2; ++c)
        if (sides > 0)
          juce::FloatVectorOperations::copy(both[c], own[std::min(c, sides - 1)], samples);
        else
          juce::FloatVectorOperations::clear(both[c], samples);
      for (const auto& effect : effects) PlayEffect(effect, samples);
      if (line != nullptr) line->Play(both, both, samples, plan.latency.tracks - late, fresh_);
      own = both;
      sides = 2;
    }
    float peak = 0.0f;
    for (int c = 0; c < 2; ++c) {
      float& gain = unit->gains[static_cast<size_t>(c)];
      // One output has the louder, so that pan loses nothing there.
      const float full =
          channels == 1 ? std::max(gains[0], gains[1]) : gains[static_cast<size_t>(c)];
      const float last = gain, wanted = leaves || silent ? 0.0f : full;
      gain = std::clamp(wanted, last - most, last + most);
      if (sides == 0 || c >= channels) continue;
      if (last == 0.0f && gain == 0.0f) continue;  // As nothing times infinity isn't nothing.
      const int side = std::min(c, sides - 1);
      peak = std::max(peak, std::max(last, gain) * Loudest(own[side], samples));
      const float* const from = own[side];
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
  PlayMix(plan, out, channels, start, samples);
  cut_ = false;
  if (runs) jumped_ = false;
}

void Rack::PlayEffect(const Plan::Effect& effect, int samples) {
  auto& [unit, on, late, line] = effect;
  auto* const* const both = bus_.getArrayOfWritePointers();
  juce::AudioBuffer<float> audio(unit->audio.getArrayOfWritePointers(),
                                 unit->audio.getNumChannels(), samples);
  audio.clear();
  const int in = std::min(2, unit->plugin.getMainBusNumInputChannels());
  for (int c = 0; c < in; ++c) audio.copyFrom(c, 0, both[c], samples);
  if (in == 1) {
    audio.applyGain(0, 0, samples, 0.5f);
    audio.addFrom(0, 0, both[1], samples, 0.5f);
  }
  unit->now.clear();
  {
    const Running running(board_.audio, unit->number);
    unit->plugin.processBlock(audio, unit->now);
  }
  const bool leaves = unit->leaves, wanted = on && !leaves;
  auto* const* const past = past_.getArrayOfWritePointers();
  // Once it is no longer heard, the way past it gets shorter, as it will be without it.
  if (line != nullptr)
    line->Play(both, past, samples, leaves && unit->wet == 0.0f ? 0 : late, fresh_);
  const bool there = line == nullptr || line->Is(late);
  float target = 0.0f;
  if (wanted) target = there || unit->wet > 0.0f ? 1.0f : 0.0f;
  const float most = static_cast<float>(samples / (kFade * rate_));
  const float last = fresh_ ? target : unit->wet;
  unit->wet = std::clamp(target, last - most, last + most);
  if (leaves && unit->wet == 0.0f && (line == nullptr || line->Is(0))) unit->gone = true;

  const int out = std::min(2, unit->plugin.getMainBusNumOutputChannels());
  const bool none = out == 0 || (last == 0.0f && unit->wet == 0.0f);
  const float each = (unit->wet - last) / static_cast<float>(samples);
  for (int c = 0; c < 2; ++c) {
    const float* const dry = line == nullptr ? both[c] : past[c];
    if (none) {
      if (dry != both[c]) juce::FloatVectorOperations::copy(both[c], dry, samples);
      continue;
    }
    const float* const wet = audio.getReadPointer(std::min(c, out - 1));
    if (last == 1.0f && unit->wet == 1.0f) {
      juce::FloatVectorOperations::copy(both[c], wet, samples);
      continue;
    }
    for (int i = 0; i < samples; ++i) {
      const float part = last + each * static_cast<float>(i);
      both[c][i] = dry[i] * (1.0f - part) + wet[i] * part;
    }
  }
}

void Rack::PlayMix(const Plan& plan, float* const* out, int channels, int start, int samples) {
  const int sides = std::min(channels, 2);
  if (!plan.effects.empty() && sides > 0) {
    auto* const* const both = bus_.getArrayOfWritePointers();
    for (int c = 0; c < 2; ++c)
      juce::FloatVectorOperations::copy(both[c], out[std::min(c, sides - 1)] + start, samples);
    for (const auto& effect : plan.effects) PlayEffect(effect, samples);
    if (sides == 1) {
      juce::FloatVectorOperations::add(both[0], both[1], samples);
      juce::FloatVectorOperations::multiply(both[0], 0.5f, samples);
    }
    for (int c = 0; c < sides; ++c)
      juce::FloatVectorOperations::copy(out[c] + start, both[c], samples);
  }
  const float most = static_cast<float>(samples / (kFade * rate_));
  const float target = plan.silent ? 0.0f : 1.0f;
  const float last = fresh_ ? target : mix_gain_;
  mix_gain_ = std::clamp(target, last - most, last + most);
  if (last == 1.0f && mix_gain_ == 1.0f) return;
  juce::AudioBuffer<float> audio(out, sides, start, samples);
  if (last == 0.0f && mix_gain_ == 0.0f) return audio.clear();
  audio.applyGainRamp(0, samples, last, mix_gain_);
}

}  // namespace engine
