#include "domains/media/libs/engine/engine.h"

#include <algorithm>
#include <utility>

#include "domains/media/libs/engine/messages.h"
#include "domains/media/libs/engine/modes.h"
#include "domains/media/libs/engine/process.h"
#include "domains/media/libs/engine/watchdog.h"

namespace engine {
namespace {

// A plug-in that takes this long over a block, which lasts a few milliseconds, has hung.
constexpr int kLongestBlock = 1000 / Engine::kTickMs;
// Dying within this much play counts towards giving up.
constexpr int kSoon = 10'000 / Engine::kTickMs;
constexpr int kMostUnexplained = 3;

bool Off(Engine::State state) {
  return state == Engine::State::kCrashed || state == Engine::State::kHung;
}

}  // namespace

Engine::Engine(juce::File program, Choice choice, juce::RelativeTime patience)
    : program_(std::move(program)),
      patience_(static_cast<int>(patience.inMilliseconds()) / kTickMs),
      choice_(std::move(choice)) {
  Start();
  startTimer(kTickMs);
}

Engine::~Engine() = default;

void Engine::Start() {
  if (process_ != nullptr) return;
  unexplained_ = 0;
  Launch();
}

void Engine::Launch() {
  played_ = 0;
  told_ = 0;
  resuming_ = playing_;
  passes_ = playing_ && !counts_in_ ? pass_ + 1 : 0;
  process_ = Process::Start(program_, kEngineMode);
  if (process_ != nullptr) watchdog_.emplace(*process_, kLongestBlock, patience_);
  SendChoice();
  SendTimeline();
  SendMix(kMix), SendCurves(kMix);
  for (const auto& [track, chain] : chains_)
    if (chain.bus) SendMix(track), SendCurves(track), SendSounds(track);
  SendChains();  // As there may be no plug-in to load.
  // Effects first, so that nothing is heard without them.
  std::set<int> loaded;
  const auto load = [&](int track) {
    const auto found = tracks_.find(track);
    if (found != tracks_.end() && !Off(found->second.state) && loaded.insert(track).second)
      Load(track);
  };
  for (const auto& [track, chain] : chains_)
    for (const auto& effect : chain.links) load(effect.number);
  for (const auto& [track, state] : tracks_) load(track);
}

void Engine::SendChoice() {
  if (process_ != nullptr) process_->channel().Send(Pack({Kind::kChoose, 0, Write(choice_)}));
}

void Engine::Set(int track, const juce::PluginDescription& plugin,
                 const juce::MemoryBlock& settings) {
  Unload(track);
  tracks_[track] = {plugin, settings};
  heard_.erase(track);
  Load(track);
}

void Engine::Load(int track) {
  auto& loading = tracks_.at(track);
  loading.state = State::kLoading;
  loading.error.clear();
  const int number = numbers_[track] = ++last_number_;
  if (process_ == nullptr) return;
  juce::MemoryOutputStream out;
  out.writeString(loading.plugin.createXml()->toString());
  out << loading.settings;
  // First, so that once it plays it has the keyboards.
  if (track == listening_) SendListening();
  SendMix(track);  // And is as loud as it should be.
  SendCurves(track);
  // What it moves has to know it by its new number.
  for (const auto& [other, curves] : curves_)
    if (std::ranges::count(curves.signals, track, &Signal::from) > 0) SendCurves(other);
  SendChains();  // And in its place, if it is an effect.
  process_->channel().Send(Pack({Kind::kLoad, number, out.getMemoryBlock()}));
  SendNotes(track);
}

void Engine::Unload(int track) {
  TakePlayed();  // While it is known whose they are.
  const auto number = numbers_.find(track);
  if (number == numbers_.end()) return;
  if (process_ != nullptr) {
    // Silent at once, as removing it waits for any that is loading.
    process_->channel().Send(Pack({Kind::kNotes, number->second, Write(std::vector<Note>())}));
    process_->channel().Send(Pack({Kind::kRemove, number->second}));
  }
  restoring_.erase(number->second);
  numbers_.erase(number);
  on_cut(track);
}

void Engine::Remove(int track) {
  Unload(track);
  tracks_.erase(track);
  notes_.erase(track);
  mixes_.erase(track);
  curves_.erase(track);
  sounds_.erase(track);
  if (const auto chain = chains_.find(track); chain != chains_.end() && chain->second.bus)
    SendSounds(track, {});
  heard_.erase(track);
}

void Engine::Restore(int track, const juce::MemoryBlock& settings) {
  tracks_.at(track).settings = settings;
  const auto number = numbers_.find(track);
  if (process_ == nullptr || number == numbers_.end()) return;
  ++restoring_[number->second];
  process_->channel().Send(Pack({Kind::kRestore, number->second, settings}));
}

void Engine::TurnOn(int track) {
  if (const auto state = tracks_.at(track).state; !Off(state) && state != State::kFailed) return;
  Unload(track);
  Load(track);
}

void Engine::Play(int track, const juce::MidiMessage& message) {
  const auto number = numbers_.find(track);
  if (process_ == nullptr || number == numbers_.end()) return;
  process_->channel().Send(
      Pack({Kind::kPlay,
            number->second,
            {message.getRawData(), static_cast<size_t>(message.getRawDataSize())}}));
}

void Engine::SetNotes(int track, std::vector<Note> notes) {
  notes_[track] = std::move(notes);
  SendNotes(track);
}

void Engine::SendNotes(int track) {
  const auto number = numbers_.find(track);
  const auto notes = notes_.find(track);
  if (process_ == nullptr || number == numbers_.end() || notes == notes_.end()) return;
  process_->channel().Send(Pack({Kind::kNotes, number->second, Write(notes->second)}));
}

void Engine::SetSounds(int track, std::vector<Sound> sounds) {
  auto& last = sounds_[track];
  if (std::exchange(last, std::move(sounds)) != last) SendSounds(track);
}

void Engine::SendSounds(int track, const std::vector<Sound>& sounds) {
  if (process_ != nullptr) process_->channel().Send(Pack({Kind::kSounds, -track, Write(sounds)}));
}

void Engine::SendSounds(int track) {
  const auto sounds = sounds_.find(track);
  const auto chain = chains_.find(track);
  if (sounds != sounds_.end() && chain != chains_.end() && chain->second.bus)
    SendSounds(track, sounds->second);
}

void Engine::SetMix(int track, const Mix& mix) {
  const auto [last, first] = mixes_.try_emplace(track, mix);
  if (std::exchange(last->second, mix) != mix || first) SendMix(track);
}

void Engine::SendMix(int track) {
  const auto mix = mixes_.find(track);
  if (process_ == nullptr || !There(track) || mix == mixes_.end()) return;
  process_->channel().Send(Pack({Kind::kMix, NumberOf(track), Write(mix->second)}));
}

bool Engine::There(int track) const {
  const auto chain = chains_.find(track);
  return track == kMix || numbers_.contains(track) || (chain != chains_.end() && chain->second.bus);
}

void Engine::SetCurves(int track, Curves curves) {
  const auto [last, first] = curves_.try_emplace(track);
  if (last->second == curves && !first) return;
  last->second = std::move(curves);
  SendCurves(track);
}

void Engine::SendCurves(int track) {
  const auto curves = curves_.find(track);
  if (process_ == nullptr || !There(track) || curves == curves_.end()) return;
  auto ours = curves->second;
  for (auto& signal : ours.signals) signal.from = NumberOf(signal.from);
  process_->channel().Send(Pack({Kind::kCurves, NumberOf(track), Write(ours)}));
}

void Engine::SetChains(Chains chains) {
  const auto before = std::exchange(chains_, std::move(chains));
  if (before == chains_) return;
  // First, so that none is too loud as it comes.
  for (const auto& [number, chain] : chains_) {
    const auto was = before.find(number);
    if (chain.bus && (was == before.end() || !was->second.bus))
      SendMix(number), SendCurves(number), SendSounds(number);
  }
  // Or it would keep what was in their files.
  for (const auto& [track, was] : before) {
    const auto chain = chains_.find(track);
    if (was.bus && (chain == chains_.end() || !chain->second.bus)) SendSounds(track, {});
  }
  SendChains();
}

int Engine::NumberOf(int track) const {
  const auto number = numbers_.find(track);
  return track == kMix || track == 0 ? track : number == numbers_.end() ? -track : number->second;
}

void Engine::SendChains() {
  if (process_ == nullptr) return;
  Chains chains;
  for (const auto& [track, ours] : chains_) {
    auto& chain = chains[NumberOf(track)];
    chain.bus = ours.bus;
    chain.signals = ours.signals;
    for (const int each : ours.follows) chain.follows.push_back(NumberOf(each));
    chain.out = {NumberOf(ours.out.to), ours.out.gain};
    for (const auto& send : ours.sends)
      chain.sends.push_back({NumberOf(send.to), send.gain, send.curve});
    for (const auto& effect : ours.links) {
      const auto number = numbers_.find(effect.number);
      if (number == numbers_.end()) continue;
      chain.links.push_back({number->second, effect.on, NumberOf(effect.hears)});
      chain.silent |= effect.on && tracks_.at(effect.number).lost;
    }
  }
  process_->channel().Send(Pack({Kind::kChains, 0, Write(chains)}));
}

void Engine::SetTimeline(const Timeline& timeline) {
  timeline_ = timeline;
  SendTimeline();
}

void Engine::SendTimeline() {
  if (process_ != nullptr) process_->channel().Send(Pack({Kind::kTimeline, 0, Write(timeline_)}));
}

void Engine::PlaySong(double from, bool count_in) {
  TakePlayed();
  playing_ = true;
  position_ = from;
  counts_in_ = count_in;
  pass_ = passes_ = count_ = 0;
  if (!resuming_) SendPlay();
}

void Engine::SendPlay() {
  if (process_ == nullptr) return;
  const auto kind = counts_in_ ? Kind::kCountIn : Kind::kPlaySong;
  process_->channel().Send(Pack({kind, 0, Write(position_)}));
  ++told_;
}

void Engine::TakePlayed() {
  if (process_ == nullptr) return;
  process_->board().played.Take([&](const Played& played) {
    const auto track = TrackOf(played.plugin);
    if (played.told != told_ || track == tracks_.end()) return;
    const int size = juce::MidiMessage::getMessageLengthFromFirstByte(played.data[0]);
    on_played({track->first, played.tick, passes_ + played.pass, {played.data.data(), size}});
  });
}

void Engine::StopSong() {
  TakePlayed();
  count_ = 0;
  // One that has yet to go on after a crash isn't playing in this process, which doesn't know the
  // place.
  const bool plays = std::exchange(playing_, false) && !std::exchange(resuming_, false);
  if (process_ == nullptr || !plays) return;
  process_->channel().Send(Pack({Kind::kStopSong, 0}));
  ++told_;
}

void Engine::Show(int track) {
  const auto number = numbers_.find(track);
  if (process_ == nullptr || number == numbers_.end()) return;
  process_->channel().Send(Pack({Kind::kShow, number->second}));
}

void Engine::Fetch(std::function<void()> done, const std::set<int>& only) {
  fetching_.push_back(std::move(done));
  if (process_ == nullptr) return;
  juce::MemoryOutputStream plugins;
  for (const int track : only)
    if (const auto number = numbers_.find(track); number != numbers_.end())
      plugins.writeInt(number->second);
  process_->channel().Send(Pack({Kind::kFetch, ++asked_, plugins.getMemoryBlock()}));
}

void Engine::Fetched() {
  for (const auto& done : std::exchange(fetching_, {})) done();
}

void Engine::Listen(int track) {
  listening_ = track;
  SendListening();
}

void Engine::SendListening() {
  const auto number = numbers_.find(listening_);
  if (process_ != nullptr)
    process_->channel().Send(Pack({Kind::kListen, number == numbers_.end() ? 0 : number->second}));
}

void Engine::Choose(const Choice& choice) {
  choice_ = choice;
  SendChoice();
}

std::map<int, Engine::Track>::iterator Engine::TrackOf(int plugin) {
  const auto number = std::ranges::find(numbers_, plugin, &std::pair<const int, int>::second);
  return number == numbers_.end() ? tracks_.end() : tracks_.find(number->first);
}

float Engine::TakePeak() {
  return process_ == nullptr ? 0.0f : process_->board().peak.exchange(0.0f);
}

float Engine::TakePeak(int track) {
  return process_ == nullptr ? 0.0f : process_->board().PeakOf(NumberOf(track)).exchange(0.0f);
}

bool Engine::TakeLacked() {
  return process_ != nullptr && process_->board().lacked.exchange(false);
}

float Engine::TakeLoad() {
  return process_ == nullptr ? 0.0f : process_->board().load.exchange(0.0f);
}

bool Engine::TakeReceived() {
  return process_ != nullptr && process_->board().received.exchange(false);
}

void Engine::Tick() {
  if (process_ == nullptr) {
    if (!fetching_.empty()) Fetched();
    return;
  }
  if (std::ranges::none_of(
          tracks_, [](const auto& track) { return track.second.state == State::kLoading; })) {
    ++played_;
    if (std::exchange(resuming_, false)) SendPlay();
  }
  // Until it has done as it was told, it says where it was before.
  if (const auto& board = process_->board(); board.told == told_ && told_ > 0) {
    position_ = board.position;
    pass_ = passes_ + board.pass;
    count_ = board.count;
    counts_in_ = counts_in_ && count_ > 0;
  }
  TakePlayed();
  const auto death = watchdog_->Look();
  // After that, so as to hear its last words, which may be a plug-in's latest settings.
  for (const auto& message : process_->channel().Receive(0)) Hear(message);
  if (death) {
    for (const auto& [track, state] : tracks_) on_cut(track);
    on_keys({});  // Its windows have gone with it.
    process_.reset();
    devices_ = {};
    changed_ = true;
    for (auto& [track, state] : tracks_)
      if (!Off(state.state)) state.state = State::kLoading;
    if (const auto blamed = TrackOf(death->plugin); blamed != tracks_.end()) {
      blamed->second.state = death->hung ? State::kHung : State::kCrashed;
      blamed->second.lost = true;
      unexplained_ = 0;
    } else {
      unexplained_ = played_ > kSoon ? 1 : unexplained_ + 1;
    }
    if (unexplained_ < kMostUnexplained) Launch();
    if (stopped()) playing_ = false;
  }
  for (const auto& [track, change] : std::exchange(heard_, {}))
    on_settings(track, change.drifted, change.turn);
  for (const bool again : std::exchange(undos_, {})) on_undo(again);
  if (std::exchange(changed_, false)) on_change();
  // One that hasn't played yet has nothing new to save.
  const bool none = std::ranges::none_of(
      tracks_, [](const auto& track) { return track.second.state == State::kPlaying; });
  if (!fetching_.empty() && (death || none || answered_ == asked_)) Fetched();
}

void Engine::Hear(const juce::MemoryBlock& packed) {
  const auto message = Unpack(packed);
  if (message.kind == Kind::kFetched) {
    answered_ = message.plugin;
    return;
  }
  if (message.kind == Kind::kDevices) {
    devices_ = ReadDevices(message.rest);
    changed_ = true;
    return;
  }
  if (message.kind == Kind::kKeys) return on_keys(message.rest.toString());
  if (message.kind == Kind::kUndo) return undos_.push_back(!message.rest.isEmpty());
  const auto found = TrackOf(message.plugin);
  if (found == tracks_.end()) return;
  auto& track = found->second;
  if (message.kind == Kind::kPlaying || message.kind == Kind::kOffers) {
    auto offers = ReadOffers(message.rest);
    track.sidechain = offers.sidechain;
    track.parameters = std::move(offers.parameters);
    track.outputs = std::move(offers.outputs);
    track.main = offers.main;
    if (message.kind == Kind::kOffers) return;
    track.state = State::kPlaying;
    if (std::exchange(track.lost, false)) SendChains();
  }
  if (message.kind == Kind::kTouched)
    return on_touched(found->first, message.rest.toString().toStdString());
  if (message.kind == Kind::kFailed) {
    track.state = State::kFailed;
    track.error = message.rest.toString();
  }
  if (message.kind == Kind::kRestored) {
    if (--restoring_[message.plugin] == 0) restoring_.erase(message.plugin);
    return;
  }
  if (message.kind == Kind::kSettings || message.kind == Kind::kDrifted ||
      message.kind == Kind::kTurned) {
    if (restoring_.contains(message.plugin)) return;
    auto& change = heard_[found->first];
    change.drifted &= message.kind == Kind::kDrifted;
    juce::MemoryInputStream in(message.rest, false);
    if (message.kind == Kind::kTurned) {
      // None loads twice by one number, so no two turns are the same.
      const std::pair turn{message.plugin, in.readInt()};
      if (std::exchange(last_turn_, turn) != turn) ++turn_;
      change.turn = turn_;
    }
    track.settings.reset();
    in.readIntoMemoryBlock(track.settings);
    return;
  }
  changed_ = true;
}

}  // namespace engine
