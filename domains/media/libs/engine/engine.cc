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
constexpr int kSoon = 10'000 / Engine::kTickMs;
constexpr int kMostUnexplained = 3;

bool Off(Engine::State state) {
  return state == Engine::State::kCrashed || state == Engine::State::kHung;
}

}  // namespace

Engine::Engine(juce::File program, juce::RelativeTime patience)
    : program_(std::move(program)),
      patience_(static_cast<int>(patience.inMilliseconds()) / kTickMs) {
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
  age_ = 0;
  audio_ = message_ = {};
  process_ = Process::Start(program_);
  for (const auto& [track, state] : tracks_)
    if (!Off(state.state)) Load(track);
}

void Engine::Set(int track, const juce::PluginDescription& plugin,
                 const juce::MemoryBlock& settings) {
  tracks_[track] = {plugin, settings};
  Load(track);
}

void Engine::Load(int track) {
  auto& loading = tracks_.at(track);
  loading.state = State::kLoading;
  loading.error.clear();
  loading.request = ++requests_;
  if (process_ == nullptr) return;
  juce::MemoryOutputStream out;
  out.writeString(loading.plugin.createXml()->toString());
  out << loading.settings;
  process_->channel().Send(Pack({Kind::kSet, track, loading.request, out.getMemoryBlock()}));
}

void Engine::Remove(int track) {
  tracks_.erase(track);
  if (process_ != nullptr) process_->channel().Send(Pack({Kind::kRemove, track}));
}

void Engine::TurnOn(int track) {
  if (Off(tracks_.at(track).state)) Load(track);
}

void Engine::Play(int track, const juce::MidiMessage& message) {
  if (process_ != nullptr)
    process_->channel().Send(
        Pack({Kind::kPlay,
              track,
              0,
              {message.getRawData(), static_cast<size_t>(message.getRawDataSize())}}));
}

float Engine::TakePeak() {
  return process_ == nullptr ? 0.0f : process_->board().peak.exchange(0.0f);
}

void Engine::Tick() {
  if (process_ == nullptr) return;
  ++age_;
  const auto death = FindDeath();
  // After that, so as to hear its last words, which may be a plug-in's latest settings.
  for (const auto& message : process_->channel().Receive(0)) Hear(message);
  if (death) {
    process_.reset();
    changed_ = true;
    for (auto& [track, state] : tracks_)
      if (!Off(state.state)) state.state = State::kLoading;
    if (const auto blamed = tracks_.find(death->track); blamed != tracks_.end()) {
      blamed->second.state = death->state;
      unexplained_ = 0;
    } else {
      unexplained_ = age_ > kSoon ? 1 : unexplained_ + 1;
    }
    if (unexplained_ < kMostUnexplained) Launch();
  }
  if (std::exchange(changed_, false)) on_change();
}

std::optional<Engine::Death> Engine::FindDeath() {
  const auto& board = process_->board();
  if (const int crashed = board.crashed; crashed != 0)
    return Death{std::max(crashed, 0), State::kCrashed};
  if (const auto status = process_->Status()) {
    // One that left without a crash of its own to record: a plug-in called exit, or used up its
    // stack. Anything else that ends it comes from outside.
    const bool from_within =
        WIFEXITED(*status) || WTERMSIG(*status) == SIGSEGV || WTERMSIG(*status) == SIGBUS;
    const int running = board.audio.track != 0 ? board.audio.track : board.message.track;
    return Death{from_within ? running : 0, State::kCrashed};
  }
  const auto hung = [](Watch& watch, const Board::Thread& thread, int limit) {
    const unsigned turns = thread.turns;
    const int track = thread.track;
    watch.still = track != 0 && turns == watch.turns ? watch.still + 1 : 0;
    watch.turns = turns;
    return watch.still > limit ? track : 0;
  };
  const int audio = hung(audio_, board.audio, kLongestBlock);
  const int message = hung(message_, board.message, patience_);
  if (audio != 0 || message != 0) return Death{audio != 0 ? audio : message, State::kHung};
  return std::nullopt;
}

void Engine::Hear(const juce::MemoryBlock& packed) {
  const auto message = Unpack(packed);
  const auto found = tracks_.find(message.track);
  if (found == tracks_.end() || found->second.request != message.request) return;
  auto& track = found->second;
  if (message.kind == Kind::kPlaying) track.state = State::kPlaying;
  if (message.kind == Kind::kFailed) {
    track.state = State::kFailed;
    track.error = message.rest.toString();
  }
  if (message.kind == Kind::kSettings) track.settings = message.rest;
  changed_ = true;
}

}  // namespace engine
