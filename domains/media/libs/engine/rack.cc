#include "domains/media/libs/engine/rack.h"

#include <algorithm>
#include <bit>
#include <bitset>
#include <chrono>
#include <cmath>
#include <functional>
#include <iterator>
#include <limits>
#include <numbers>
#include <set>
#include <string>
#include <thread>
#include <tuple>
#include <utility>

#include "domains/media/libs/engine/loader.h"

namespace engine {
namespace {

// In seconds. A gain takes the first to change by 1, and none is above 2.
constexpr double kFade = 0.01, kClick = 0.03;
constexpr double kQuickFade = 0.001;  // The same, of a volume that signals move.
// Neither the tracks nor the mix wait for longer.
constexpr double kLatest = 1.0;

float Loudest(const float* audio, int samples) {
  const auto range = juce::FloatVectorOperations::findMinAndMax(audio, samples);
  return std::max(-range.getStart(), range.getEnd());
}

double InBeats(double ticks) { return ticks / static_cast<double>(kTicksPerBeat); }

// So that the audio thread is the first to touch none of it. What they had is lost.
void MakeRoom(juce::AudioBuffer<float>& audio, int channels, int samples) {
  audio.setSize(channels, samples);
  audio.setNotClear();  // Or what it takes for clear already may be memory that nothing touched.
  audio.clear();
}
void MakeRoom(juce::MidiBuffer& midi) {
  midi.data.clearQuick();
  midi.data.insertMultiple(0, 0, NotePlayer::kRoom);
  midi.clear();  // Which keeps the room.
}

}  // namespace

// Ends every key and what holds them.
void LetGoOfAll(juce::MidiBuffer& midi) {
  midi.addEvent(juce::MidiMessage::allNotesOff(1), 0);
  // Each on its own too, as a plug-in may not know the message for all of them.
  midi.addEvent(juce::MidiMessage::controllerEvent(1, 64, 0), 0);
  midi.addEvent(juce::MidiMessage::controllerEvent(1, 1, 0), 0);
  midi.addEvent(juce::MidiMessage::pitchWheel(1, 8192), 0);
  midi.addEvent(juce::MidiMessage::allControllersOff(1), 0);
}

struct Rack::Unit : Fading {
  Unit(int its, juce::AudioProcessor& of) : number(its), plugin(of) {}

  const int number;
  juce::AudioProcessor& plugin;
  juce::AudioBuffer<float> audio = {};
  // What came from outside for all of what is asked for at once, and all for the part that plays
  // now.
  juce::MidiBuffer midi = {}, now = {}, some = {};  // The last is for some of that.
  NotePlayer player = {};
  int edit = 0;                        // The last that `player` followed.
  std::optional<int> lets_go = {};     // As its part had it last, once it has played.
  std::bitset<16 * 128> pressed = {};  // By hand, a channel after another.

  // Of what it has from outside.
  void LetGo() {
    for (size_t key = 0; key < pressed.size(); ++key)
      if (pressed[key])
        midi.addEvent(juce::MidiMessage::noteOff(static_cast<int>(key / 128) + 1,
                                                 static_cast<int>(key % 128)),
                      0);
    pressed.reset();
    LetGoOfAll(midi);
  }
  void Hear(const juce::uint8* data, int size, int at) {
    const int kind = data[0] & 0xf0;
    if (kind == 0x80 || kind == 0x90)
      pressed.set(static_cast<size_t>((data[0] & 0x0f) * 128 + (data[1] & 0x7f)),
                  kind == 0x90 && data[2] > 0);
    midi.addEvent(data, size, at);
  }
  // Whoever changes the plan has these.
  bool is_effect = false;
  int late = 0;
  std::unique_ptr<Delay> line = {};
  float wet = 0.0f;  // How much of an effect is heard, and not what goes past it.
  // Of an effect: what its sidechain hears, and whether there is any for now.
  juce::AudioBuffer<float> side = {};
  bool hears = false;
  // By their own IDs, those that can be automated.
  std::map<std::string, juce::AudioProcessorParameter*> parameters = {};
  std::atomic<bool> moved = false;  // Any of them, by a curve or a signal.
  // Those that signals move, and where they would be without.
  std::vector<std::pair<juce::AudioProcessorParameter*, float>> bases = {};
  std::int64_t expects = -1;  // Where in the song its next sample is if that goes on.

  void MakeRoom(int block) {
    if (plugin.getBusCount(true) > 1) engine::MakeRoom(side, 2, block);
    engine::MakeRoom(
        audio, std::max(plugin.getTotalNumInputChannels(), plugin.getTotalNumOutputChannels()),
        block);
    for (auto* const each : {&midi, &now, &some}) engine::MakeRoom(*each);
  }
};

// What a part keeps from one plan to the next.
struct Rack::Strip : Fading {
  juce::AudioBuffer<float> bus = {};  // What a bus has from the others.
  SoundPlayer player = {};            // And what it plays itself.
};

struct Rack::Sounds {
  TimedSounds all;
  int edit;  // No two have the same.
};

struct Rack::Way : Fading {
  float gain = 0.0f;    // As it is now, on its way to that of its Route.
  bool levels = false;  // Its `sides` have the level of a curve in them too.
  // The same of the volume and pan of what it is out of, once it has played.
  std::optional<std::array<float, 2>> sides = {};
  std::unique_ptr<Delay> line = {};
  // As it last played: what people had set, its volume, pan and level without what envelopes add,
  // and for how many samples more what was done by hand can be on its way.
  std::tuple<Mix, bool, int, int> set = {};
  std::array<float, 3> base = {};
  int turns = 0;
};

// The Curves of a part or an effect.
struct Rack::Moves {
  int number = 0;  // No two have the same.
  std::optional<TimedCurve> volume = {}, pan = {};
  struct Parameter {
    juce::AudioProcessorParameter* parameter;
    TimedCurve curve;
    std::vector<Signal> signals = {};
  };
  std::vector<Parameter> parameters = {};
  std::vector<Signal> volume_signals = {}, pan_signals = {};
};

// The Curve of a send.
struct Rack::Level {
  int number;  // As that of Moves.
  Curve points;
  TimedCurve curve;
};

// The latest that an instrument played.
struct Rack::History {
  History(int channels, int most)
      : kept(channels, static_cast<int>(std::bit_ceil(static_cast<unsigned>(most)))) {
    kept.clear();
  }

  void Write(const juce::AudioBuffer<float>& audio, int samples) {
    for (int i = 0; i < samples;) {
      const int to = Place(written + i), some = std::min(samples - i, kept.getNumSamples() - to);
      for (int c = 0; c < kept.getNumChannels(); ++c) kept.copyFrom(c, to, audio, c, i, some);
      i += some;
    }
    written += samples;
  }
  // `back` samples before the last.
  float At(int channel, int back) const {
    return kept.getSample(channel, Place(written - 1 - back));
  }
  // Adds `samples` of them, the last of which is that far back.
  void AddTo(float* to, int channel, float depth, int samples, int back) const {
    for (int i = 0; i < samples;) {
      const int from = Place(written - samples - back + i),
                some = std::min(samples - i, kept.getNumSamples() - from);
      juce::FloatVectorOperations::addWithMultiply(to + i, kept.getReadPointer(channel, from),
                                                   depth, some);
      i += some;
    }
  }

  int Place(std::int64_t at) const { return static_cast<int>(at & (kept.getNumSamples() - 1)); }

  juce::AudioBuffer<float> kept;
  std::int64_t written = 0;
};

Rack::Rack(Board& board) : board_(board) {
  board.Touch();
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
  for (auto* const each : {&both_, &past_, &pulled_}) MakeRoom(*each, 2, block);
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
    LetGoOfAll(unit->midi);
  }
  const std::scoped_lock lock(changing_);
  clicks_.reset();
  for (const auto& [key, way] : ways_) way->line.reset();
  histories_.clear();
  for (const auto& [number, strip] : strips_)
    if (strip->bus.getNumChannels() > 0) MakeRoom(strip->bus, 2, block), strip->player = {};
  for (const auto& [number, unit] : all_) {
    unit->line.reset();
    unit->late = unit->plugin.getLatencySamples();
  }
  Change([](Plan&) {});
}

void Rack::Add(int number, juce::AudioProcessor& plugin) {
  auto unit = std::make_unique<Unit>(number, plugin);
  unit->MakeRoom(block_);
  plugin.setPlayHead(&place_);
  unit->late = plugin.getLatencySamples();
  for (auto* const parameter : Automatable(plugin))
    unit->parameters[parameter->getParameterID().toStdString()] = parameter;
  unit->bases.resize(unit->parameters.size());  // So that it has touched its room already.
  unit->bases.clear();
  std::vector<Unit*> waiting;
  {
    const std::scoped_lock lock(changing_);
    for (const auto& [owner, chain] : chains_) {
      if (std::ranges::count(chain.links, number, &Link::number) == 0) continue;
      unit->is_effect = true;
      if (chain.silent) unit->wet = 1.0f;  // So that once it isn't, nothing goes past the effect.
    }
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
    CompileMoves(number, *plan.tempo);
    if (unit->is_effect) return;
    Compile(plan.parts.emplace_back(number, unit.get(), nullptr, 0), *plan.tempo);
  });
  all_[number] = std::move(unit);
}

void Rack::FadeOut(const std::vector<Fading*>& all) {
  for (auto* const each : all) {
    each->gone = false;
    each->leaves = true;
  }
  if (all.empty() || !plays_) return;
  // Two blocks, the fade, and an effect's way back to no delay, unless a plug-in is slow. If the
  // output has stopped asking, only the first to go waits for it.
  const auto end = std::chrono::steady_clock::now() +
                   std::chrono::duration<double>(4 * kFade + 0.05 + 4 * block_ / rate_);
  plays_ = false;
  while (!std::ranges::all_of(all, [](const auto* each) { return each->gone.load(); }) &&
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
  return has(owned_->mix.effects) || std::ranges::any_of(owned_->parts, [&](const auto& part) {
           return part.unit == &unit || has(part.effects);
         });
}

void Rack::SetCurves(int number, const Curves& curves) {
  const std::scoped_lock lock(changing_);
  curves_[number] = curves;
  Change([&](Plan& plan) { CompileMoves(number, *plan.tempo); });
}

void Rack::CompileMoves(int number, const TempoMap& tempo) {
  moves_.erase(number);
  const auto curves = curves_.find(number);
  if (curves == curves_.end()) return;
  const auto& [volume, pan, parameters, signals] = curves->second;
  Moves moves;
  if (!volume.empty()) moves.volume.emplace(volume, tempo);
  if (!pan.empty()) moves.pan.emplace(pan, tempo);
  if (const auto unit = here_.find(number); unit != here_.end())
    for (const auto& [id, curve] : parameters)
      if (const auto found = unit->second->parameters.find(id);
          found != unit->second->parameters.end() && !curve.empty()) {
        auto& moved = moves.parameters.emplace_back(found->second, TimedCurve(curve, tempo));
        for (const auto& signal : signals)
          if (signal.to == Signal::To::kParameter && signal.parameter == id)
            moved.signals.push_back(signal);
      }
  for (const auto& signal : signals) {
    if (signal.to == Signal::To::kVolume) moves.volume_signals.push_back(signal);
    if (signal.to == Signal::To::kPan) moves.pan_signals.push_back(signal);
  }
  moves.number = ++last_moves_;
  if (moves.volume || moves.pan || !moves.parameters.empty() || !signals.empty())
    moves_[number] = std::make_shared<const Moves>(std::move(moves));
}

void Rack::CompileSends(const TempoMap& tempo) {
  const auto last = std::exchange(sends_, {});
  for (const auto& [from, chain] : chains_)
    for (const auto& send : chain.sends) {
      if (send.curve.empty()) continue;
      const std::pair way{from, send.to};
      const auto was = last.find(way);
      // One that stays as it is must not fade to itself.
      sends_[way] = was != last.end() && was->second->points == send.curve
                        ? was->second
                        : std::make_shared<const Level>(++last_moves_, send.curve,
                                                        TimedCurve(send.curve, tempo));
    }
}

void Rack::Remove(int number) {
  TakeOut(number);
  const std::scoped_lock lock(changing_);
  notes_.erase(number);
  mixes_.erase(number);
  curves_.erase(number);
}

void Rack::TakeOut(int number) {
  const auto unit = all_.find(number);
  std::vector<Fading*> leaving;
  if (unit != all_.end()) {
    const std::scoped_lock lock(changing_);
    if (Routed(*unit->second)) leaving.push_back(unit->second.get());
    for (const auto& part : owned_->parts)
      if (part.unit == unit->second.get())
        for (const auto& route : part.ears) leaving.push_back(route.way);
  }
  FadeOut(leaving);
  {
    const std::scoped_lock lock(changing_);
    moves_.erase(number);
    if (unit == all_.end()) return;
    here_.erase(number);
    Change([&](Plan& plan) {
      std::erase_if(plan.parts, [&](const auto& part) { return part.unit == unit->second.get(); });
    });
  }
  LeaveOld();
  DropUnused();
  unit->second->plugin.setPlayHead(nullptr);
  all_.erase(unit);
}

void Rack::SetNotes(int number, std::vector<Note> notes) {
  const std::scoped_lock lock(changing_);
  notes_[number] = std::move(notes);
  Change([&](Plan& plan) {
    for (auto& part : plan.parts)
      if (part.unit != nullptr && part.number == number) Compile(part, *plan.tempo);
  });
}

void Rack::SetSounds(int number, std::vector<PlacedSound> sounds) {
  const std::scoped_lock lock(changing_);
  sounds_[number] = std::move(sounds);
  Change([&](Plan& plan) { CompileSounds(number, *plan.tempo); });
}

void Rack::CompileSounds(int number, const TempoMap& tempo) {
  timed_[number] = std::make_shared<const Sounds>(TimedSounds(sounds_.at(number), tempo), ++edits_);
}

void Rack::SetMix(int number, const Mix& mix) {
  const std::scoped_lock lock(changing_);
  mixes_[number] = mix;
  Change([](Plan&) {});
}

void Rack::SetChains(const Chains& chains) {
  std::vector<Fading*> moving;
  {
    const std::scoped_lock lock(changing_);
    moving = Closing(chains);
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
    // It won't hear of the end of a key that one it followed still holds.
    for (const auto& [number, chain] : chains_)
      if (const auto now = chains.find(number); std::ranges::any_of(chain.follows, [&](int each) {
            return now == chains.end() || std::ranges::count(now->second.follows, each) == 0;
          }))
        ++lets_go_[number];
    chains_ = chains;
    Change([&](Plan& plan) { CompileSends(*plan.tempo); });
  }
  if (moving.empty()) return;
  LeaveOld();
  for (auto* const each : moving) each->leaves = each->gone = false;
  DropUnused();
}

std::vector<Rack::Fading*> Rack::Closing(const Chains& chains) {
  const auto last = std::exchange(chains_, chains);
  auto next = *owned_;
  Route(next);
  chains_ = last;
  std::set<const Way*> stay;
  std::map<int, bool> silent;
  for (const auto& part : next.parts) {
    silent[part.number] = part.silent;
    for (const auto* const routes : {&part.outs, &part.ears})
      for (const auto& route : *routes) stay.insert(route.way);
  }
  std::vector<Fading*> closing;
  if (next.mix.silent && !owned_->mix.silent) closing.push_back(&mix_);
  for (const auto& part : owned_->parts) {
    for (const auto* const routes : {&part.outs, &part.ears})
      for (const auto& route : *routes)
        if (!stay.contains(route.way)) closing.push_back(route.way);
    if (!part.silent && silent[part.number]) closing.push_back(part.strip);
  }
  return closing;
}

void Rack::DropUnused() {
  const std::scoped_lock lock(changing_);
  std::set<const Way*> ways;
  std::set<const Strip*> strips;
  for (const auto& route : owned_->mix.outs) ways.insert(route.way);
  for (const auto& part : owned_->parts) {
    strips.insert(part.strip);
    for (const auto* const routes : {&part.outs, &part.ears})
      for (const auto& route : *routes) ways.insert(route.way);
  }
  std::erase_if(ways_, [&](const auto& way) { return !ways.contains(way.second.get()); });
  std::erase_if(strips_, [&](const auto& strip) { return !strips.contains(strip.second.get()); });
}

bool Rack::TakeMoved(int number) {
  const std::scoped_lock lock(changing_);
  const auto unit = here_.find(number);
  return unit != here_.end() && unit->second->moved.exchange(false);
}

std::set<const juce::AudioProcessorParameter*> Rack::Curved(int number) {
  const std::scoped_lock lock(changing_);
  std::set<const juce::AudioProcessorParameter*> curved;
  if (const auto moves = moves_.find(number); moves != moves_.end() && moves->second)
    for (const auto& each : moves->second->parameters) curved.insert(each.parameter);
  return curved;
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

int Rack::Arrives(int number) {
  const std::scoped_lock lock(changing_);
  const auto part = std::ranges::find(owned_->parts, number, &Plan::Part::number);
  return part == owned_->parts.end() ? 0 : part->arrives;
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
    effects.push_back({&unit, link.on, unit.late, unit.line.get(), moves_[link.number], late});
    late += unit.late;
  }
  return {std::move(effects), late};
}

Rack::Way& Rack::WayOf(int from, int to, bool ear, float gain) {
  auto& way = ways_[{from, to, ear}];
  if (way == nullptr) {
    way = std::make_unique<Way>();
    way->gain = gain;
  }
  return *way;
}

void Rack::Sort(Plan& plan) {
  std::map<int, size_t> places;
  for (size_t i = 0; i < plan.parts.size(); ++i) places[plan.parts[i].number] = i;
  std::vector<std::vector<size_t>> sources(plan.parts.size());
  const auto add = [&](int from, int to) {
    const auto source = places.find(from), target = places.find(to);
    if (source != places.end() && target != places.end())
      sources[target->second].push_back(source->second);
  };
  const auto add_signals = [&](int of, int owner) {
    if (const auto curves = curves_.find(of); curves != curves_.end())
      for (const auto& signal : curves->second.signals)
        if (const auto from = chains_.find(signal.from);
            from != chains_.end() && from->second.signals)
          add(signal.from, owner);
  };
  for (const auto& [number, chain] : chains_) {
    add(number, chain.out.to);
    for (const auto& send : chain.sends) add(number, send.to);
    for (const auto& link : chain.links) {
      add(link.hears, number);
      add_signals(link.number, number);
    }
  }
  for (const auto& [number, place] : places) add_signals(number, number);
  std::vector<Plan::Part> sorted;
  std::vector<bool> seen(plan.parts.size());
  const std::function<void(size_t)> visit = [&](size_t place) {
    if (seen[place]) return;
    seen[place] = true;
    for (const size_t source : sources[place]) visit(source);
    sorted.push_back(std::move(plan.parts[place]));
  };
  for (size_t i = 0; i < plan.parts.size(); ++i) visit(i);
  plan.parts = std::move(sorted);
}

void Rack::Route(Plan& plan) {
  static const Chain kNone;
  const auto chain_of = [&](int owner) -> const Chain& {
    const auto found = chains_.find(owner);
    return found == chains_.end() ? kNone : found->second;
  };
  std::erase_if(plan.parts, [&](const auto& part) {
    return part.unit == nullptr && !chain_of(part.number).bus;
  });
  for (const auto& [number, chain] : chains_)
    if (chain.bus && std::ranges::find(plan.parts, number, &Plan::Part::number) == plan.parts.end())
      plan.parts.emplace_back(number, nullptr, nullptr, 0);
  Sort(plan);
  std::map<int, int> places;
  for (int i = 0; i < std::ssize(plan.parts); ++i)
    places[plan.parts[static_cast<size_t>(i)].number] = i;

  // What each has sound from is before it, so by its turn it is known how late that all is.
  struct Heard {
    int owner;   // The place of the part that has the effect, or that of the mix.
    int before;  // How late the effect is by those before it.
    Unit* effect;
  };
  std::multimap<int, Heard> heard;  // By who is.
  const auto listen = [&](int owner, const Chain& chain, const std::vector<Plan::Effect>& effects) {
    for (const auto& effect : effects) {
      const auto link = std::ranges::find(chain.links, effect.unit->number, &Link::number);
      const auto source = places.find(link->hears);
      if (source != places.end() && effect.unit->side.getNumChannels() > 0 &&
          (owner < 0 || source->second < owner))
        heard.emplace(link->hears, Heard{owner, effect.after, effect.unit});
    }
  };
  // By who has a signal, who that moves: the place of its part, and how late it is by what is
  // before it there.
  std::multimap<int, std::pair<int, int>> moved;
  const auto source_of = [&](const Signal& signal, int owner) {
    const auto source = places.find(signal.from);
    if (source == places.end() || (owner >= 0 && source->second >= owner)) return -1;
    const auto* const unit = plan.parts[static_cast<size_t>(source->second)].unit;
    const bool there = unit != nullptr && chain_of(signal.from).signals && signal.channel >= 0 &&
                       signal.channel < unit->plugin.getTotalNumOutputChannels();
    return there ? source->second : -1;
  };
  const auto note = [&](const std::vector<Signal>& signals, int owner, int before) {
    for (const auto& signal : signals)
      if (source_of(signal, owner) >= 0) moved.emplace(signal.from, std::pair{owner, before});
  };
  const auto note_effects = [&](const std::vector<Plan::Effect>& effects, int owner) {
    for (const auto& effect : effects)
      if (effect.moves != nullptr)
        for (const auto& each : effect.moves->parameters) note(each.signals, owner, effect.after);
  };
  // Returns how late its effects are together.
  const auto fill = [&](Plan::Part& part, int owner) {
    const auto& chain = chain_of(part.number);
    int late = 0;
    std::tie(part.effects, late) = Find(chain);
    if (owner < 0) late = std::min(late, Latest());
    part.silent = chain.silent;
    part.follows = chain.follows;
    part.lets_go = lets_go_[part.number];
    part.mix = mixes_[part.number];
    part.gains = part.mix.Gains();
    part.moves = moves_[part.number];
    const auto timed = timed_.find(part.number);
    part.sounds = timed == timed_.end() ? nullptr : timed->second;
    listen(owner, chain, part.effects);
    note_effects(part.effects, owner);
    if (part.moves != nullptr)
      for (const auto* const signals : {&part.moves->volume_signals, &part.moves->pan_signals})
        note(*signals, owner, late);
    return late;
  };
  plan.latency.mix = fill(plan.mix, -1);
  std::vector<int> own;  // That of each part.
  for (int i = 0; i < std::ssize(plan.parts); ++i)
    own.push_back(fill(plan.parts[static_cast<size_t>(i)], i));

  // How late the sound is as it comes to the effects of each, and of the mix.
  std::vector<int> starts(plan.parts.size());
  plan.latency.tracks = 0;
  const auto start_of = [&](int place) -> int& {
    return place < 0 ? plan.latency.tracks : starts[static_cast<size_t>(place)];
  };
  for (int i = 0; i < std::ssize(plan.parts); ++i) {
    auto& part = plan.parts[static_cast<size_t>(i)];
    const auto& chain = chain_of(part.number);
    const auto last = std::exchange(part.strip, nullptr);
    auto& strip = strips_[part.number];
    if (strip == nullptr) {
      strip = std::make_unique<Strip>();
      if (part.unit == nullptr) MakeRoom(strip->bus, 2, block_);
    }
    part.strip = strip.get();
    const int first = part.unit == nullptr ? 0 : part.unit->late;
    auto& start = starts[static_cast<size_t>(i)];
    start = std::min(std::max(start, first), Latest());
    part.head = start - std::min(first, start);
    part.late = std::min(start + own[static_cast<size_t>(i)], Latest());
    for (auto& effect : part.effects) effect.after = std::min(effect.after + start, Latest());
    part.outs.clear();
    part.ears.clear();
    const auto go = [&](const engine::Send& send, bool out) {
      const auto found = places.find(send.to);
      const bool there = found != places.end() && found->second > i &&
                         plan.parts[static_cast<size_t>(found->second)].unit == nullptr;
      if (!there && !out) return;
      const int to = there ? found->second : -1;
      if (std::ranges::count(part.outs, to, &Plan::Route::to) > 0) return;
      part.outs.push_back(
          {&WayOf(part.number, there ? send.to : kMix, false, last ? 0.0f : send.gain), to, nullptr,
           send.gain});
      if (const auto level = sends_.find({part.number, send.to}); !out && level != sends_.end())
        part.outs.back().level = level->second;
      start_of(to) = std::max(start_of(to), part.late);
    };
    if (part.history = nullptr; chain.signals && part.unit != nullptr) {
      auto& history = histories_[part.number];
      const int outputs = part.unit->plugin.getTotalNumOutputChannels();
      if (history == nullptr || history->kept.getNumChannels() != outputs)
        history = std::make_shared<History>(outputs, 2 * Latest() + block_);
      part.history = history;
    }
    if (chain.signals) {
      const auto [begin, end] = moved.equal_range(part.number);
      for (auto each = begin; each != end; ++each)
        start_of(each->second.first) =
            std::max(start_of(each->second.first), part.unit->late - each->second.second);
    } else {
      go(chain.out, true);
      for (const auto& send : chain.sends) go(send, false);
    }
    const auto [begin, end] = heard.equal_range(part.number);
    for (auto each = begin; each != end; ++each) {
      const auto& [owner, before, effect] = each->second;
      const float gain = part.silent ? 0.0f : 1.0f;
      part.ears.push_back({&WayOf(part.number, effect->number, true, last ? 0.0f : gain), owner,
                           effect, gain, before});
      start_of(owner) = std::max(start_of(owner), part.late - before);
    }
  }
  plan.latency.tracks = std::min(plan.latency.tracks, Latest());
  for (auto& effect : plan.mix.effects)
    effect.after = plan.latency.tracks + std::min(effect.after, Latest());
  plan.mix.late = plan.latency.tracks + plan.latency.mix;
  plan.mix.outs = {{&WayOf(kMix, kMix, false, 1.0f)}};

  const auto wait = [&](Plan::Route& route, int by) {
    route.wait = std::clamp(by, 0, Latest());
    if (route.wait > 0 && !route.way->line) route.way->line = MakeDelay(Latest());
    route.line = route.way->line.get();
  };
  for (auto& part : plan.parts) {
    if (part.unit != nullptr) {
      auto& line = part.unit->line;
      if (part.head > 0 && !line) line = MakeDelay(Latest());
      part.line = line.get();
    }
    for (auto& route : part.outs) wait(route, start_of(route.to) - part.late);
    part.arrives = part.outs.empty() ? 0 : start_of(part.outs[0].to);
    // Its wait is that of the effect until now, for those before it.
    for (auto& route : part.ears) wait(route, start_of(route.to) + route.wait - part.late);
  }

  const auto pulls_of = [&](const std::vector<Signal>& signals, int owner, int late) {
    std::vector<Plan::Pull> pulls;
    for (const auto& signal : signals) {
      const int place = source_of(signal, owner);
      if (place < 0) continue;
      const auto& from = plan.parts[static_cast<size_t>(place)];
      pulls.push_back({from.history, signal.channel, signal.depth,
                       std::clamp(late - from.unit->late, 0, 2 * Latest())});
    }
    return pulls;
  };
  const auto pulled_of = [&](const Moves* moves, int owner, int late) {
    std::vector<Plan::Pulled> pulled;
    if (moves == nullptr) return pulled;
    for (size_t i = 0; i < moves->parameters.size(); ++i)
      if (const auto& signals = moves->parameters[i].signals; !signals.empty())
        pulled.push_back({i, pulls_of(signals, owner, late)});
    return pulled;
  };
  const auto pull = [&](Plan::Part& part, int owner) {
    for (auto& effect : part.effects)
      effect.pulled = pulled_of(effect.moves.get(), owner, effect.after);
    if (part.moves == nullptr) return;
    for (auto& route : part.outs) {
      const int late = part.late + route.wait;
      route.volume = pulls_of(part.moves->volume_signals, owner, late);
      route.pan = pulls_of(part.moves->pan_signals, owner, late);
    }
  };
  for (int i = 0; i < std::ssize(plan.parts); ++i) {
    auto& part = plan.parts[static_cast<size_t>(i)];
    part.pulled = pulled_of(part.moves.get(), i, 0);
    pull(part, i);
  }
  pull(plan.mix, -1);
  std::erase_if(histories_, [&](const auto& each) {
    const auto place = places.find(each.first);
    return place == places.end() ||
           plan.parts[static_cast<size_t>(place->second)].history == nullptr;
  });
  if (plan.latency.tracks + plan.latency.mix > 0 && !clicks_) clicks_ = MakeDelay(2 * Latest());
  plan.clicks = clicks_.get();
}

void Rack::SetTimeline(const Timeline& timeline) {
  const std::scoped_lock lock(changing_);
  Change([&](Plan& plan) {
    if (timeline.tempo != timeline_.tempo) {
      plan.tempo = std::make_shared<const TempoMap>(timeline.tempo);
      ++plan.tempo_edit;
      for (auto& part : plan.parts)
        if (part.unit != nullptr) Compile(part, *plan.tempo);
      for (const auto& [number, curves] : curves_) CompileMoves(number, *plan.tempo);
      for (const auto& [number, sounds] : sounds_) CompileSounds(number, *plan.tempo);
      sends_.clear();
      CompileSends(*plan.tempo);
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
  part.cues = std::make_shared<const Cues>(engine::Compile(notes_[part.number], tempo));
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
                std::span<const Tap> taps) ENGINE_NONBLOCKING {
  const juce::ScopedNoDenormals no_denormals;
  GetReadyForCrashes();
  // Said to be in use before it is known to be the latest, so Change can't miss it.
  const Plan* plan;
  do {
    plan = plan_;
    in_use_ = plan;
  } while (plan != plan_);
  plays_ = true;
  Follow(*plan);

  for (const auto& part : plan->parts)
    if (part.unit != nullptr && part.unit->lets_go.value_or(part.lets_go) != part.lets_go)
      part.unit->LetGo();

  int at = 0;  // Never back, so that no key is let go before it is pressed.
  waiting_.read(waiting_.getNumReady()).forEach([&](int i) {
    const auto& event = events_[static_cast<size_t>(i)];
    Capture(*plan, event.number, event.time, event.data);
    if (last_)
      at = static_cast<int>(std::clamp((event.time - *last_) * rate_, static_cast<double>(at),
                                       std::max(0.0, samples - 1.0)));
    for (const auto& part : plan->parts)
      if (part.unit != nullptr &&
          (part.number == event.number || std::ranges::count(part.follows, event.number) > 0))
        part.unit->Hear(event.data.data(), event.size, at);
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
    auto next = clock_;
    if (runs) {
      next.Advance(*plan->tempo, length);
      const double end = left == length ? static_cast<double>(plan->loop->end) : next.tick();
      Keep({asked_, length, clock_.tick(), end, pass_, told_, clock_.played(), clock_.samples(),
            tempo_edit_});
    }
    PlayBlock(*plan, out, channels, start, length, taps);
    if (plan->clicks == nullptr) {
      PlayClicks(*plan, out, channels, start, length);
    } else {  // As late as what they go with.
      both_.clear();
      auto* const* const both = both_.getArrayOfWritePointers();
      PlayClicks(*plan, both, 2, 0, length);
      plan->clicks->Play(both, both, length, plan->latency.tracks + plan->latency.mix, fresh_);
      for (int c = 0; c < std::min(channels, 2); ++c)
        juce::FloatVectorOperations::add(out[c] + start, both[c], length);
    }
    fresh_ = false;
    clock_ = next;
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
  for (const auto& part : plan->parts)
    if (part.unit != nullptr) part.unit->midi.clear();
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

template <typename With>
void Rack::EachPlace(const Plan& plan, int late, int samples, With with) const {
  const auto kept = [&](std::int64_t i) -> const Stretch& {
    return kept_[static_cast<size_t>(i) % kept_.size()];
  };
  // What the song counts by, as a stretch began or ended. At another tempo than now that is later
  // or earlier than it was.
  const auto samples_of = [&](const Stretch& stretch, bool ended) {
    auto by = stretch.samples;
    if (stretch.tempo_edit != tempo_edit_)
      by.origin = plan.tempo->SecondsAt(ended ? stretch.end : stretch.tick) -
                  static_cast<double>(stretch.played + (ended ? stretch.length : 0)) / by.rate;
    return by;
  };
  const auto oldest = std::max<std::int64_t>(0, keeps_ - static_cast<std::int64_t>(kept_.size()));
  const auto first = asked_ - late;
  auto next = oldest;  // The first that begins after what is left.
  for (auto end = keeps_; next < end;) {
    const auto middle = (next + end) / 2;
    if (kept(middle).at <= first)
      next = middle + 1;
    else
      end = middle;
  }
  for (int done = 0; done < samples;) {
    const auto at = first + done;
    int length = samples - done;
    if (next < keeps_)
      length = static_cast<int>(std::min<std::int64_t>(length, kept(next).at - at));
    if (next > oldest) {
      const auto& last = kept(next - 1);
      const auto into = at - last.at;
      const bool played = into < last.length;
      if (played) length = static_cast<int>(std::min<std::int64_t>(length, last.length - into));
      with(done, length, last.played + std::min<std::int64_t>(into, last.length),
           samples_of(last, !played), played);
    } else if (next < keeps_) {  // Before it all, it is where that begins.
      with(done, length, kept(next).played, samples_of(kept(next), false), false);
    } else {
      with(done, length, clock_.played(), clock_.samples(), false);
    }
    done += length;
    while (next < keeps_ && kept(next).at <= first + done) ++next;
  }
}

void Rack::SetPlace(const Plan& plan, int further) {
  auto clock = clock_;
  if (further > 0 && Runs(plan)) clock.Advance(*plan.tempo, further);
  place_.info.setPpqPosition(InBeats(clock.tick()));
  place_.info.setTimeInSeconds(clock.seconds());
  place_.info.setTimeInSamples(std::llround(clock.seconds() * rate_));
}

void Rack::Run(const Plan& plan, Unit& unit, const Moves* moves,
               const std::vector<Plan::Pulled>& pulled, int late, juce::AudioBuffer<float>& audio) {
  const Running running(board_.audio, unit.number);
  std::erase_if(unit.bases, [&](const auto& each) {
    const auto& [parameter, base] = each;
    if (std::ranges::any_of(pulled, [&](const auto& other) {
          return moves->parameters[other.place].parameter == parameter;
        }))
      return false;
    unit.moved = true;
    parameter->setValue(base);
    return true;
  });
  if (moves == nullptr || moves->parameters.empty())
    return unit.plugin.processBlock(audio, unit.now);
  int done = 0;
  const auto play = [&](int end) {
    if (end == done) return;
    if (end - done == audio.getNumSamples()) return unit.plugin.processBlock(audio, unit.now);
    juce::AudioBuffer<float> part(audio.getArrayOfWritePointers(), audio.getNumChannels(), done,
                                  end - done);
    unit.some.clear();
    unit.some.addEvents(unit.now, done, end - done, -done);
    SetPlace(plan, done);
    unit.plugin.processBlock(part, unit.some);
    done = end;
  };
  const auto set = [&](juce::AudioProcessorParameter& parameter, float to, int at) {
    if (parameter.getValue() == to) return;
    play(at);
    unit.moved = true;  // First, as its settings may be taken now.
    parameter.setValue(to);
  };
  EachPlace(plan, late, audio.getNumSamples(),
            [&](int start, int length, std::int64_t first, const Samples& samples, bool played) {
              if (!played && pulled.empty()) return;
              for (int i = 0; i < length;) {
                const auto at = first + (played ? i : 0);
                std::int64_t next = length;
                if (played)
                  for (size_t place = 0; place < moves->parameters.size(); ++place) {
                    const auto& [parameter, line, signals] = moves->parameters[place];
                    const auto piece = line.At(at, samples);
                    if (piece.end < first + length) next = std::min(next, piece.end - first);
                    if (signals.empty()) set(*parameter, piece.first, start + i);
                  }
                if (!pulled.empty()) {
                  // As often as curves, and by the song too, so that blocks make no difference.
                  constexpr std::int64_t kStep = TimedCurve::kStep;
                  const auto place_now = at + std::llround(samples.origin * samples.rate);
                  const auto counted = played ? place_now : asked_ + start + i;
                  const auto into = (counted % kStep + kStep) % kStep;
                  next = std::min<std::int64_t>(next, i + kStep - into);
                  // A late one goes round with a loop after the song has.
                  const bool begins = i == 0 && place_now != unit.expects;
                  unit.expects = place_now + (played ? next - i : 0);
                  for (const auto& [place, pulls] : pulled) {
                    const auto& [parameter, line, signals] = moves->parameters[place];
                    const auto piece = line.At(at, samples);
                    if (into != 0 && !begins && !(played && piece.begin == at)) continue;
                    float by = 0.0f;
                    for (const auto& pull : pulls)
                      by += pull.depth * pull.of->At(pull.channel, audio.getNumSamples() - 1 -
                                                                       start - i + pull.wait);
                    if (!std::isfinite(by)) by = 0.0f;
                    const auto base = std::ranges::find(unit.bases, parameter,
                                                        &decltype(unit.bases)::value_type::first);
                    if (base == unit.bases.end())
                      unit.bases.emplace_back(parameter, piece.first);
                    else
                      base->second = piece.first;
                    set(*parameter, std::clamp(piece.first + by, 0.0f, 1.0f), start + i);
                  }
                }
                i = static_cast<int>(next);
              }
            });
  play(audio.getNumSamples());
  if (done > 0) SetPlace(plan, 0);
}

void Rack::PlayMoves(const Plan& plan, const Plan::Part& part, const Plan::Route& route,
                     bool silent, const std::array<const float*, 2>& from, float* const* to,
                     int channels, int samples) {
  auto& way = *route.way;
  static const Moves kNone;
  const auto& moves = part.moves ? *part.moves : kNone;
  const bool jumps = fresh_ || !way.sides;
  auto& sides = way.sides ? *way.sides : way.sides.emplace();
  const auto add_up = [&](const std::vector<Plan::Pull>& pulls, int channel) -> const float* {
    if (pulls.empty()) return nullptr;
    float* const by = pulled_.getWritePointer(channel);
    std::fill_n(by, samples, 0.0f);
    for (const auto& pull : pulls) pull.of->AddTo(by, pull.channel, pull.depth, samples, pull.wait);
    std::replace_if(by, by + samples, [](float each) { return !std::isfinite(each); }, 0.0f);
    return by;
  };
  const float* const louder = add_up(route.volume, 0);
  const float* const across = add_up(route.pan, 1);
  const bool pulled = louder != nullptr || across != nullptr;
  // An envelope is as gentle as it means to be, but not what is done by hand or a step in a curve.
  // What is left to go once a fader could have got anywhere is the envelope's.
  const auto most = static_cast<float>(1 / (kFade * rate_)),
             quick = static_cast<float>(1 / (kQuickFade * rate_));
  const std::tuple set{part.mix, silent, moves.number, route.level ? route.level->number : 0};
  const auto fade = static_cast<int>(kFade * rate_ * std::pow(10.0, Mix::kLoudest / 20)) + 1;
  int turns = !pulled || way.set != set ? fade : way.turns;
  way.set = set;
  float step = turns > 0 ? most : quick;
  EachPlace(
      plan, part.late + route.wait, samples,
      [&](int start, int length, std::int64_t first, const Samples& by, bool played) {
        for (auto at = first; at < first + length;) {
          TimedCurve::Piece volume{.first = static_cast<float>(part.mix.volume)};
          TimedCurve::Piece pan{.first = static_cast<float>(part.mix.pan)};
          volume.last = volume.first, pan.last = pan.first;
          TimedCurve::Piece level{};
          if (moves.volume) volume = moves.volume->At(at, by);
          if (moves.pan) pan = moves.pan->At(at, by);
          if (route.level) level = route.level->curve.At(at, by);
          const auto sent = [&](std::int64_t i) { return Mix{.volume = level.At(i)}.Gains()[0]; };
          const auto gains = [&](double decibels, double side) {
            if (silent) return std::array<float, 2>();
            auto both = Mix{decibels, side, part.mix.mute}.Gains();
            if (channels == 1) both.fill(std::max(both[0], both[1]));
            return both;
          };
          const auto begin = std::max({volume.begin, pan.begin, level.begin}),
                     end = std::min({volume.end, pan.end, level.end});
          const bool levels = played && level.first != level.last;
          const bool changes =
              levels || (played && (volume.first != volume.last || pan.first != pan.last));
          // In a line between the two, so that only those have to be worked out.
          const float sent_first = sent(levels ? begin : at),
                      sent_last = levels ? sent(end) : sent_first;
          const auto sent_at = [&](std::int64_t i) {
            if (!levels) return sent_first;
            return sent_first + (sent_last - sent_first) * static_cast<float>(i - begin) /
                                    static_cast<float>(end - begin);
          };
          const auto until = played ? std::min(end, first + length) : first + length;
          const auto follow = [&](std::int64_t i, const std::array<float, 2>& wanted) {
            for (size_t c = 0; c < 2; ++c) {
              const float in = from[c][start + i - first];
              auto& gain = sides[c];
              // Where there is no sound, nothing can click.
              gain = in == 0.0f || (jumps && start == 0 && i == first)
                         ? wanted[c]
                         : std::clamp(wanted[c], gain - step, gain + step);
              // As that may be infinite.
              to[c][start + i - first] = gain == 0.0f ? 0.0f : in * gain;
            }
          };
          if (pulled) {
            constexpr auto kRange = static_cast<float>(Mix::kLoudest - Mix::kQuietest);
            constexpr auto kQuietest = static_cast<float>(Mix::kQuietest),
                           kLoudest = static_cast<float>(Mix::kLoudest);
            // As Mix::Gains has it, in the time that there is for each sample.
            const float per_decibel = std::log2(10.0f) / 20;
            float loud = kQuietest - 1, gain = 0.0f;
            const auto base_at = [&](std::int64_t i) {
              return std::array{volume.At(i), pan.At(i), sent_at(i)};
            };
            const auto base = base_at(at);
            const auto far = [&](float a, float b) { return std::abs(a - b) > most; };
            if (far(std::exp2(base[0] * per_decibel), std::exp2(way.base[0] * per_decibel)) ||
                far(base[1], way.base[1]) || far(base[2], way.base[2]))
              turns = fade, step = most;
            way.base = base_at(played ? until - 1 : at);
            for (auto i = at; i < until; ++i) {
              const auto place = start + i - first;
              float now = volume.At(played ? i : at), side = pan.At(played ? i : at);
              if (louder) now += louder[place] * kRange;
              if (across) side += across[place] * 2;
              now = std::clamp(now, kQuietest, kLoudest);
              side = std::clamp(side, -1.0f, 1.0f);
              if (std::exchange(loud, now) != now)
                gain = silent || part.mix.mute || now == kQuietest ? 0.0f
                                                                   : std::exp2(now * per_decibel);
              std::array wanted{gain * std::min(1.0f, 1 - side), gain * std::min(1.0f, 1 + side)};
              if (channels == 1) wanted.fill(std::max(wanted[0], wanted[1]));
              if (route.level)
                for (float& each : wanted) each *= sent_at(played ? i : at);
              follow(i, wanted);
              if (turns > 0 && (--turns == 0 || sides == wanted)) turns = 0, step = quick;
            }
          } else {
            const auto gains_at = [&](std::int64_t i) { return gains(volume.At(i), pan.At(i)); };
            const auto a = gains_at(changes ? begin : at), b = changes ? gains_at(end) : a;
            const auto over = changes ? static_cast<float>(end - begin) : 1.0f;
            for (auto i = at; i < until; ++i) {
              auto wanted = a;
              if (changes)
                for (size_t c = 0; c < 2; ++c)
                  wanted[c] += (b[c] - a[c]) * static_cast<float>(i - begin) / over;
              if (route.level)
                for (float& each : wanted) each *= sent_at(i);
              follow(i, wanted);
            }
          }
          at = until;
        }
      });
  way.turns = turns;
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
  SetPlace(plan, 0);

  const auto clear = [&](float* const* to) {
    for (int c = 0; c < channels; ++c) juce::FloatVectorOperations::clear(to[c] + start, samples);
  };
  clear(out);
  for (const auto& tap : taps) clear(tap.out);
  for (const auto& part : plan.parts)
    if (part.unit == nullptr) part.strip->bus.clear(0, samples);
  for (const auto& part : plan.parts) {
    auto* const unit = part.unit;
    auto& strip = *part.strip;
    // Both sides of what it has so far, and where that may change.
    std::array<const float*, 2> own{};
    float* const* both = both_.getArrayOfWritePointers();
    bool leaves = false;
    if (unit == nullptr) {
      both = strip.bus.getArrayOfWritePointers();
      own = {both[0], both[1]};
      if (part.sounds != nullptr)
        EachPlace(plan, part.head, samples,
                  [&](int from, int length, std::int64_t first, const Samples& by, bool played) {
                    const std::array to{both[0] + from, both[1] + from};
                    if (!strip.player.Play(part.sounds->all, part.sounds->edit, first, by, played,
                                           to.data(), length))
                      board_.lacked = true;
                  });
    } else {
      juce::AudioBuffer<float> audio(unit->audio.getArrayOfWritePointers(),
                                     unit->audio.getNumChannels(), samples);
      audio.clear();
      unit->now.clear();
      {
        // Only if JUCE has given it to the plug-in for another, which it does a few times at most.
        const MayBlock may_block;
        unit->now.ensureSize(NotePlayer::kRoom);
      }
      const bool edited = std::exchange(unit->edit, part.edit) != part.edit;
      // Or it is new, so that it has what sounds where the song is.
      const bool again = std::exchange(unit->lets_go, part.lets_go) != part.lets_go;
      if (cut_ || again) unit->player.LetGo(unit->now);
      if (runs && edited) unit->player.Follow(*part.cues, clock_, unit->now);
      // After what those end, so that a key that is pressed now sounds.
      unit->now.addEvents(unit->midi, start, samples, -start);
      if (runs && (jumped_ || again)) unit->player.Hold(*part.cues, clock_, unit->now);
      if (runs) unit->player.Play(*part.cues, clock_, samples, unit->now);
      Run(plan, *unit, part.moves.get(), part.pulled, 0, audio);
      if (part.history != nullptr) part.history->Write(unit->audio, samples);
      leaves = unit->leaves;
      const int sides = std::min(2, unit->plugin.getMainBusNumOutputChannels());
      if (sides > 0) own = {audio.getReadPointer(0), audio.getReadPointer(sides - 1)};
      if (!part.effects.empty() || part.line != nullptr) {
        for (size_t c = 0; c < 2; ++c)
          if (sides > 0)
            juce::FloatVectorOperations::copy(both[c], own[c], samples);
          else
            juce::FloatVectorOperations::clear(both[c], samples);
        own = {both[0], both[1]};
        if (part.line != nullptr) part.line->Play(both, both, samples, part.head, fresh_);
      }
    }
    for (const auto& effect : part.effects) PlayEffect(plan, effect, both, samples);

    const bool any = own[0] != nullptr;
    // Before its volume, which each way out has for itself.
    for (const auto& route : part.ears)
      if (any)
        PlayRoute(plan, route, Wait(route, own, samples), {1.0f, 1.0f}, {1.0f, 1.0f}, out, 2, 0,
                  samples, nullptr);
      else if (route.way->leaves)
        route.way->gone = true;
    const bool silent = leaves || part.silent || strip.leaves;
    bool quiet = true;
    for (const auto& route : part.outs) {
      const bool first = &route == part.outs.data();
      const Tap* its = nullptr;
      for (const auto& tap : taps)
        if (tap.number == part.number && first) its = &tap;
      if (any) {
        const float peak =
            PlayOut(plan, part, route, silent, own, out, channels, start, samples, its);
        if (first) Raise(board_.PeakOf(part.number), peak);
        quiet = quiet && route.way->sides == std::array<float, 2>();
      } else if (route.way->leaves) {
        route.way->gone = true;
      }
    }
    if (quiet) {
      if (leaves) unit->gone = true;
      if (strip.leaves) strip.gone = true;
    }
  }
  PlayMix(plan, out, channels, start, samples);
  cut_ = false;
  if (runs) jumped_ = false;
}

std::array<const float*, 2> Rack::Wait(const Plan::Route& route,
                                       const std::array<const float*, 2>& from, int samples) {
  if (route.line == nullptr) return from;
  auto* const* const late = past_.getArrayOfWritePointers();
  route.line->Play(from.data(), late, samples, route.wait, fresh_);
  return {late[0], late[1]};
}

float Rack::PlayOut(const Plan& plan, const Plan::Part& part, const Plan::Route& route, bool silent,
                    const std::array<const float*, 2>& own, float* const* out, int channels,
                    int start, int samples, const Tap* tap) {
  const auto loudest = [&](const std::array<const float*, 2>& sound,
                           const std::array<float, 2>& gains) {
    float peak = 0.0f;
    for (size_t c = 0; c < static_cast<size_t>(std::min(channels, 2)); ++c)
      if (gains[c] > 0.0f) peak = std::max(peak, gains[c] * Loudest(sound[c], samples));
    return peak;
  };
  constexpr std::array kFull{1.0f, 1.0f};
  auto sound = Wait(route, own, samples);
  // A level goes from the one to the other, so that as a curve comes or goes it is as loud as it
  // was.
  if (auto& way = *route.way; way.levels != (route.level != nullptr)) {
    way.levels = !way.levels;
    if (route.gain > 0.0f && way.sides) {
      for (float& side : *way.sides) side *= way.gain / route.gain;
      // The rest is the level's, as a side above its own would take as much longer to come down.
      const float most = std::max({1.0f, part.gains[0], part.gains[1]});
      const float over = std::max(1.0f, std::max((*way.sides)[0], (*way.sides)[1]) / most);
      for (float& side : *way.sides) side /= over;
      way.gain = route.gain * over;
    }
  }
  if (route.level != nullptr || !route.volume.empty() || !route.pan.empty() ||
      (part.moves != nullptr && (part.moves->volume || part.moves->pan))) {
    auto* const* const moved = past_.getArrayOfWritePointers();
    PlayMoves(plan, part, route, silent, sound, moved, channels, samples);
    sound = {moved[0], moved[1]};
    PlayRoute(plan, route, sound, kFull, kFull, out, channels, start, samples, tap);
    return loudest(sound, kFull);
  }
  auto& sides = route.way->sides;
  const float most = static_cast<float>(samples / (kFade * rate_));
  std::array<float, 2> last{}, now{};
  for (size_t c = 0; c < 2; ++c) {
    // One output has the louder, so that pan loses nothing there.
    const float full = channels == 1 ? std::max(part.gains[0], part.gains[1]) : part.gains[c];
    const float wanted = silent ? 0.0f : full;
    last[c] = fresh_ || !sides ? wanted : (*sides)[c];
    now[c] = std::clamp(wanted, last[c] - most, last[c] + most);
  }
  sides = now;
  PlayRoute(plan, route, sound, last, now, out, channels, start, samples, tap);
  return loudest(own, {std::max(last[0], now[0]), std::max(last[1], now[1])});
}

void Rack::PlayRoute(const Plan& plan, const Plan::Route& route,
                     const std::array<const float*, 2>& sound, const std::array<float, 2>& last,
                     const std::array<float, 2>& now, float* const* out, int channels, int start,
                     int samples, const Tap* tap) {
  auto& way = *route.way;
  const float most = static_cast<float>(samples / (kFade * rate_));
  const bool leaves = way.leaves;
  const float wanted = leaves ? 0.0f : route.gain;
  const float before = fresh_ ? wanted : way.gain;
  way.gain = std::clamp(wanted, before - most, before + most);
  if (leaves && way.gain == 0.0f) way.gone = true;
  float* const* to = out;
  if (route.ear != nullptr) {
    to = route.ear->side.getArrayOfWritePointers();
    route.ear->hears = true;
    for (int c = 0; c < 2; ++c) juce::FloatVectorOperations::clear(to[c], samples);
  } else if (route.to >= 0) {
    to = plan.parts[static_cast<size_t>(route.to)].strip->bus.getArrayOfWritePointers();
  }
  const bool mixes = to == out;
  for (size_t c = 0; c < static_cast<size_t>(mixes ? std::min(channels, 2) : 2); ++c) {
    const float first = last[c] * before, end = now[c] * way.gain;
    if (first == 0.0f && end == 0.0f) continue;  // As nothing times infinity isn't nothing.
    const float each = (end - first) / static_cast<float>(samples);
    const auto add = [&](float* into) {
      if (first == end)
        return juce::FloatVectorOperations::addWithMultiply(into, sound[c], end, samples);
      for (int i = 0; i < samples; ++i)
        into[i] += sound[c][i] * (first + each * static_cast<float>(i));
    };
    add(to[c] + (mixes ? start : 0));
    if (tap != nullptr && c < static_cast<size_t>(channels)) add(tap->out[c] + start);
  }
}

void Rack::PlayEffect(const Plan& plan, const Plan::Effect& effect, float* const* both,
                      int samples) {
  const auto& [unit, on, late, line, moves, after, pulled] = effect;
  juce::AudioBuffer<float> audio(unit->audio.getArrayOfWritePointers(),
                                 unit->audio.getNumChannels(), samples);
  audio.clear();
  const int in = std::min(2, unit->plugin.getMainBusNumInputChannels());
  for (int c = 0; c < in; ++c) audio.copyFrom(c, 0, both[c], samples);
  if (in == 1) {
    audio.applyGain(0, 0, samples, 0.5f);
    audio.addFrom(0, 0, both[1], samples, 0.5f);
  }
  if (std::exchange(unit->hears, false)) {
    const int first = unit->plugin.getChannelIndexInProcessBlockBuffer(true, 1, 0);
    const int sides = std::min(2, unit->plugin.getChannelCountOfBus(true, 1));
    for (int c = 0; c < sides; ++c) audio.copyFrom(first + c, 0, unit->side, c, 0, samples);
    if (sides == 1) {
      audio.applyGain(first, 0, samples, 0.5f);
      audio.addFrom(first, 0, unit->side, 1, 0, samples, 0.5f);
    }
  }
  unit->now.clear();
  Run(plan, *unit, moves.get(), pulled, after, audio);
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
  auto* const* const both = both_.getArrayOfWritePointers();
  for (int c = 0; c < 2; ++c)
    if (sides > 0)
      juce::FloatVectorOperations::copy(both[c], out[std::min(c, sides - 1)] + start, samples);
    else
      juce::FloatVectorOperations::clear(both[c], samples);
  for (const auto& effect : plan.mix.effects) PlayEffect(plan, effect, both, samples);
  if (sides == 1) {
    juce::FloatVectorOperations::add(both[0], both[1], samples);
    juce::FloatVectorOperations::multiply(both[0], 0.5f, samples);
  }
  for (int c = 0; c < sides; ++c) juce::FloatVectorOperations::clear(out[c] + start, samples);
  const auto& route = plan.mix.outs[0];
  PlayOut(plan, plan.mix, route, plan.mix.silent || mix_.leaves, {both[0], both[1]}, out, channels,
          start, samples, nullptr);
  if (mix_.leaves && route.way->sides == std::array<float, 2>()) mix_.gone = true;
}

}  // namespace engine
