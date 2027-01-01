#include "domains/media/libs/engine/sound_loader.h"

#include <algorithm>
#include <optional>
#include <utility>

#include "domains/media/libs/engine/sound_file.h"

namespace engine {

SoundLoader::SoundLoader(Set set) : set_(std::move(set)), thread_([this] { Run(); }) {}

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
    wanted_[number] = std::move(sounds);
    due_.insert(number);
  }
  changed_.notify_one();
}

void SoundLoader::SetRate(double rate) {
  {
    const std::scoped_lock lock(lock_);
    if (std::exchange(rate_, rate) == rate) return;
  }
  changed_.notify_one();
}

void SoundLoader::Run() {
  std::map<juce::File, std::shared_ptr<const Recording>> read;  // Nothing for what can't be.
  double rate = 0.0;
  for (;;) {
    std::map<int, std::vector<PlacedSound>> ready;
    std::optional<juce::File> next;
    {
      std::unique_lock lock(lock_);
      const auto find = [&] {
        next.reset();
        for (const auto& [number, sounds] : wanted_)
          for (const auto& sound : sounds)
            if (!next && !read.contains(sound.file)) next = sound.file;
        return next.has_value();
      };
      changed_.wait(
          lock, [&] { return ends_ || (rate_ > 0 && (rate != rate_ || !due_.empty() || find())); });
      if (ends_) return;
      if (std::exchange(rate, rate_) != rate_) read.clear();
      std::set<juce::File> used;
      for (const auto& [number, sounds] : wanted_)
        for (const auto& sound : sounds) used.insert(sound.file);
      std::erase_if(read, [&](const auto& each) { return !used.contains(each.first); });
      for (const int number : std::exchange(due_, {})) {
        auto& placed = ready[number];
        for (const auto& [file, at, length, from] : wanted_[number])
          if (const auto found = read.find(file); found != read.end() && found->second)
            placed.push_back({found->second, at, length, from});
        if (wanted_[number].empty()) wanted_.erase(number);
      }
      find();
    }
    for (auto& [number, sounds] : ready) set_(number, std::move(sounds));
    if (!next) continue;
    juce::String error;
    read[*next] = ReadRecording(*next, rate, error);
    const std::scoped_lock lock(lock_);
    for (const auto& [number, sounds] : wanted_)
      if (std::ranges::count(sounds, *next, &Sound::file) > 0) due_.insert(number);
  }
}

}  // namespace engine
