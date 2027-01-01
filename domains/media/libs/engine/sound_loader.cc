#include "domains/media/libs/engine/sound_loader.h"

#include <algorithm>
#include <set>
#include <utility>

#include "domains/media/libs/engine/sound_file.h"

namespace engine {

SoundLoader::SoundLoader(Set set) : set_(std::move(set)), thread_([this] { Read(); }) {}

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
    const std::scoped_lock lock(lock_);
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
  }
  Place(number);
  changed_.notify_one();
}

void SoundLoader::SetRate(double rate) {
  {
    const std::scoped_lock lock(lock_);
    if (std::exchange(rate_, rate) == rate) return;
    read_.clear();
  }
  changed_.notify_one();
}

void SoundLoader::Place(int number) {
  const std::scoped_lock placing(placing_);
  std::vector<PlacedSound> placed;
  {
    const std::scoped_lock lock(lock_);
    if (const auto sounds = wanted_.find(number); sounds != wanted_.end())
      for (const auto& [file, at, length, from, repeats] : sounds->second)
        if (const auto found = read_.find(file); found != read_.end() && found->second != nullptr)
          placed.push_back({found->second, at, length, from, repeats});
  }
  set_(number, std::move(placed));
}

std::optional<juce::File> SoundLoader::Next() const {
  if (rate_ > 0)
    for (const auto& [number, sounds] : wanted_)
      for (const auto& sound : sounds)
        if (!read_.contains(sound.file)) return sound.file;
  return std::nullopt;
}

void SoundLoader::Read() {
  for (;;) {
    std::optional<juce::File> file;
    double rate;
    {
      std::unique_lock lock(lock_);
      changed_.wait(lock, [&] { return ends_ || (file = Next()).has_value(); });
      if (ends_) return;
      rate = rate_;
    }
    juce::String error;
    auto recording = ReadRecording(*file, rate, error);
    std::vector<int> theirs;
    {
      const std::scoped_lock lock(lock_);
      if (rate != rate_) continue;
      for (const auto& [number, sounds] : wanted_)
        if (std::ranges::count(sounds, *file, &Sound::file) > 0) theirs.push_back(number);
      if (theirs.empty()) continue;
      read_[*file] = std::move(recording);
    }
    for (const int number : theirs) Place(number);
  }
}

}  // namespace engine
