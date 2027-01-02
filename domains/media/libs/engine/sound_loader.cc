#include "domains/media/libs/engine/sound_loader.h"

#include <algorithm>
#include <iterator>
#include <set>
#include <utility>

#include "domains/media/libs/engine/sound_file.h"

namespace engine {
namespace {

constexpr double kBegins = 0.5;  // In seconds.

bool Here(const std::vector<Ahead>& all) {
  return std::ranges::all_of(all, [](const auto& each) { return each.sound->Has(each.piece); });
}

}  // namespace

SoundLoader::SoundLoader(Set set, std::function<double()> where, Times times)
    : set_(std::move(set)), where_(std::move(where)), times_(times), thread_([this] { Read(); }) {}

SoundLoader::~SoundLoader() {
  {
    const std::scoped_lock lock(lock_);
    ends_ = true;
  }
  changed_.notify_one();
  thread_.join();
}

void SoundLoader::Load(int number, std::vector<Sound> sounds) {
  {
    std::unique_lock lock(lock_);
    if (const auto last = wanted_.find(number); last != wanted_.end() && last->second == sounds)
      std::erase_if(read_, [&](const auto& each) {
        return each.second != nullptr && each.second->pieces != nullptr &&
               std::ranges::count(sounds, each.first, &Sound::file) > 0;
      });
    if (sounds.empty())
      wanted_.erase(number);
    else
      wanted_[number] = std::move(sounds);
    std::set<juce::File> used;
    for (const auto& [each, all] : wanted_)
      for (const auto& sound : all) used.insert(sound.file);
    std::erase_if(read_, [&](const auto& each) {
      return each.second == nullptr || !used.contains(each.first);
    });
    placed_[number] = Placed(number);
    Wait(lock, [&] { return Next(placed_[number]); });
  }
  Place(number);
  changed_.notify_one();
}

void SoundLoader::SetRate(double rate) {
  {
    const std::scoped_lock lock(lock_);
    if (std::exchange(rate_, rate) == rate) return;
    read_.clear();
    placed_.clear();
  }
  changed_.notify_one();
}

void SoundLoader::Wait(std::unique_lock<std::mutex>& lock,
                       const std::function<std::vector<Ahead>()>& for_all) {
  if (slow_ || Here(for_all())) return;
  changed_.notify_one();
  slow_ = !came_.wait_for(lock, times_.patience, [&] { return Here(for_all()); });
}

void SoundLoader::SetTimeline(const Timeline& timeline) {
  std::unique_lock lock(lock_);
  const double tick = tempo_.TickAt(from_);
  tempo_ = TempoMap(timeline.tempo);
  from_ = tempo_.SecondsAt(tick);
  loop_ = timeline.loop;
  changed_.notify_one();
  Wait(lock, [&] { return From(tempo_.SecondsAt(where_()) - kBehind, kBehind + kBegins); });
}

void SoundLoader::Prepare(double from) {
  std::unique_lock lock(lock_);
  from_ = tempo_.SecondsAt(from);
  slow_ = false;
  changed_.notify_one();
  Wait(lock, [&] { return From(from_, kBegins); });
}

std::vector<Ahead> SoundLoader::From(double from, double seconds) const {
  std::vector<Ahead> all;
  for (const auto& [number, sounds] : placed_) AddAhead(sounds, tempo_, from, seconds, all);
  return all;
}

std::vector<Ahead> SoundLoader::Near() const {
  std::vector<Ahead> all;
  const auto add = [&](double from, double seconds) {
    std::ranges::move(From(from, seconds), std::back_inserter(all));
  };
  add(from_, kBegins);
  add(tempo_.SecondsAt(where_()) - kBehind, kBehind + kAhead);
  add(from_, kAhead);
  if (loop_) add(tempo_.SecondsAt(static_cast<double>(loop_->start)), kAhead);
  return all;
}

std::vector<PlacedSound> SoundLoader::Placed(int number) const {
  std::vector<PlacedSound> placed;
  if (const auto sounds = wanted_.find(number); sounds != wanted_.end())
    for (const auto& [file, at, length, from, repeats] : sounds->second)
      if (const auto found = read_.find(file); found != read_.end() && found->second != nullptr)
        placed.push_back({found->second, at, length, from, repeats});
  return placed;
}

std::vector<Ahead> SoundLoader::Next(const std::vector<PlacedSound>& sounds) const {
  std::vector<Ahead> all;
  AddAhead(sounds, tempo_, tempo_.SecondsAt(where_()) - kBehind, kBehind + kBegins, all);
  return all;
}

void SoundLoader::Place(int number) {
  const std::scoped_lock placing(placing_);
  std::vector<PlacedSound> placed;
  {
    const std::scoped_lock lock(lock_);
    placed = placed_[number] = Placed(number);
  }
  set_(number, std::move(placed));
}

std::optional<juce::File> SoundLoader::NextFile() const {
  if (rate_ > 0)
    for (const auto& [number, sounds] : wanted_)
      for (const auto& sound : sounds)
        if (!read_.contains(sound.file)) return sound.file;
  return std::nullopt;
}

void SoundLoader::Read() {
  constexpr std::chrono::milliseconds kLooks{50};
  for (;;) {
    std::optional<juce::File> file;
    std::optional<Ahead> next;
    double rate;
    {
      std::unique_lock lock(lock_);
      if (ends_) return;
      came_.notify_all();
      std::vector<std::shared_ptr<LongSound>> all;
      for (const auto& [each, recording] : read_)
        if (recording && recording->pieces) all.push_back(recording->pieces);
      if (!all.empty()) {
        const auto near = Near();
        const auto lacks = std::ranges::find_if(
            near, [](const auto& each) { return !each.sound->Has(each.piece); });
        if (lacks != near.end())
          next = *lacks;
        else
          slow_ = false;
        KeepOnly(near, all, times_.stays);
      }
      if (!next && !(file = NextFile())) {
        all.empty() ? changed_.wait(lock) : void(changed_.wait_for(lock, kLooks));
        continue;
      }
      rate = rate_;
    }
    if (next) {
      next->sound->Read(next->piece);
      continue;
    }
    juce::String error;
    auto recording = ReadRecording(*file, rate, error);
    std::vector<Ahead> first;
    if (recording) {
      const std::scoped_lock lock(lock_);
      std::vector<PlacedSound> placed;
      for (const auto& [number, sounds] : wanted_)
        for (const auto& [of, at, length, from, repeats] : sounds)
          if (of == *file) placed.push_back({recording, at, length, from, repeats});
      first = Next(placed);
    }
    for (const auto& each : first) each.sound->Read(each.piece);
    std::vector<int> theirs;
    {
      const std::scoped_lock lock(lock_);
      if (rate != rate_) continue;
      for (const auto& [number, sounds] : wanted_)
        if (std::ranges::count(sounds, *file, &Sound::file) > 0) theirs.push_back(number);
      if (theirs.empty()) continue;
      read_[*file] = std::move(recording);
      for (const int number : theirs) placed_[number] = Placed(number);
    }
    for (const int number : theirs) Place(number);
  }
}

}  // namespace engine
