#include "domains/media/libs/engine/engine.h"

#include <sys/wait.h>

#include <algorithm>
#include <csignal>
#include <utility>

#include "domains/media/libs/engine/messages.h"
#include "domains/media/libs/engine/process.h"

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
  audio_ = message_ = {};
  interrupted_ = false;
  told_ = 0;
  resuming_ = playing_;
  passes_ = playing_ && !counts_in_ ? pass_ + 1 : 0;
  process_ = Process::Start(program_);
  SendChoice();
  SendTimeline();
  for (const auto& [track, state] : tracks_)
    if (!Off(state.state)) Load(track);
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
  numbers_.erase(number);
  on_cut(track);
}

void Engine::Remove(int track) {
  Unload(track);
  tracks_.erase(track);
  notes_.erase(track);
  heard_.erase(track);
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
  const auto death = FindDeath();
  // After that, so as to hear its last words, which may be a plug-in's latest settings.
  for (const auto& message : process_->channel().Receive(0)) Hear(message);
  if (death) {
    for (const auto& [track, state] : tracks_) on_cut(track);
    process_.reset();
    devices_ = {};
    changed_ = true;
    for (auto& [track, state] : tracks_)
      if (!Off(state.state)) state.state = State::kLoading;
    if (const auto blamed = TrackOf(death->plugin); blamed != tracks_.end()) {
      blamed->second.state = death->state;
      unexplained_ = 0;
    } else {
      unexplained_ = played_ > kSoon ? 1 : unexplained_ + 1;
    }
    if (unexplained_ < kMostUnexplained) Launch();
    if (stopped()) playing_ = false;
  }
  for (const int track : std::exchange(heard_, {})) on_settings(track);
  if (std::exchange(changed_, false)) on_change();
  // One that hasn't played yet has nothing new to save.
  const bool none = std::ranges::none_of(
      tracks_, [](const auto& track) { return track.second.state == State::kPlaying; });
  if (!fetching_.empty() && (death || none || answered_ == asked_)) Fetched();
}

std::optional<Engine::Death> Engine::FindDeath() {
  const auto status = process_->Status();  // First, as it records a crash before it goes.
  const auto& board = process_->board();
  if (const int crashed = board.crashed; crashed != 0)
    return Death{std::max(crashed, 0), interrupted_ ? State::kHung : State::kCrashed};
  if (status) {
    // One that left without a crash of its own to record: a plug-in ended it, or used up its stack.
    // macOS says SIGILL for the last. Anything else that ends it comes from outside.
    const bool from_within = WIFEXITED(*status) || WTERMSIG(*status) == SIGSEGV ||
                             WTERMSIG(*status) == SIGBUS || WTERMSIG(*status) == SIGILL;
    // The message thread is seldom in a plug-in, so one that it was in is the likelier.
    const int running = board.message.plugin != 0 ? board.message.plugin : board.audio.plugin;
    return Death{from_within ? running : 0, State::kCrashed};
  }
  const auto still = [](Watch& watch, unsigned turns) {
    watch.still = turns == watch.turns ? watch.still + 1 : 0;
    watch.turns = turns;
    return watch.still;
  };
  const int playing = board.audio.plugin;
  if (still(audio_, board.audio.turns) > kLongestBlock && playing != 0)
    return Death{playing, State::kHung};
  if (still(message_, board.message.turns) > patience_) {
    const int asked = board.message.plugin;
    if (asked != 0 || interrupted_) return Death{asked, State::kHung};
    process_->Interrupt();
    interrupted_ = true;
    message_.still -= kLongestBlock;  // Which is long enough to say it.
  }
  return std::nullopt;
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
  const auto found = TrackOf(message.plugin);
  if (found == tracks_.end()) return;
  auto& track = found->second;
  if (message.kind == Kind::kPlaying) track.state = State::kPlaying;
  if (message.kind == Kind::kFailed) {
    track.state = State::kFailed;
    track.error = message.rest.toString();
  }
  if (message.kind == Kind::kSettings) {
    track.settings = message.rest;
    heard_.insert(found->first);
    return;
  }
  changed_ = true;
}

}  // namespace engine
