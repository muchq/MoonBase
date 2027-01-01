#include "domains/media/apps/studio/waves.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "domains/media/libs/engine/sound_file.h"

namespace studio {

Peaks::Peaks(juce::AudioFormatReader& reader, const std::function<bool()>& stops)
    : rate_(reader.sampleRate) {
  constexpr int kAtOnce = 256 * kFinest;
  const int channels = static_cast<int>(reader.numChannels);
  juce::AudioBuffer<float> audio(std::min(channels, 2), kAtOnce);
  for (juce::int64 at = 0; at < reader.lengthInSamples && !stops(); at += kAtOnce) {
    const int samples =
        static_cast<int>(std::min<juce::int64>(kAtOnce, reader.lengthInSamples - at));
    if (!reader.read(&audio, 0, samples, at, true, true)) return;
    for (int i = 0; i < samples; i += kFinest) {
      auto& range = levels_[0].emplace_back();
      for (int c = 0; c < audio.getNumChannels(); ++c) {
        const auto found = juce::FloatVectorOperations::findMinAndMax(
            audio.getReadPointer(c, i), std::min(kFinest, samples - i));
        range = {std::min(range.low, found.getStart()), std::max(range.high, found.getEnd())};
      }
    }
  }
  while (levels_.back().size() > kCoarser) {
    std::vector<Range> next;
    for (size_t i = 0; i < levels_.back().size(); ++i) {
      if (i % kCoarser == 0) next.emplace_back();
      const auto& each = levels_.back()[i];
      next.back() = {std::min(next.back().low, each.low), std::max(next.back().high, each.high)};
    }
    levels_.push_back(std::move(next));
  }
}

Peaks::Range Peaks::Between(double from, double to) const {
  const double first = from * rate_, last = to * rate_;
  size_t level = 0;
  double wide = kFinest;  // What each of that level has.
  for (; level + 1 < levels_.size() && wide * kCoarser <= last - first; ++level) wide *= kCoarser;
  const auto& all = levels_[level];
  const auto place = [&](double sample) {
    return static_cast<size_t>(std::clamp(sample / wide, 0.0, static_cast<double>(all.size())));
  };
  Range range;
  if (last < 0) return range;
  for (size_t i = place(first); i < std::min(all.size(), place(last) + 1); ++i)
    range = {std::min(range.low, all[i].low), std::max(range.high, all[i].high)};
  return range;
}

Waves::Waves() : thread_([this] { Read(); }) {}

Waves::~Waves() {
  {
    const std::scoped_lock lock(lock_);
    ends_ = true;
  }
  changed_.notify_one();
  thread_.join();
}

const Peaks* Waves::Of(const juce::File& file) {
  const std::scoped_lock lock(lock_);
  if (const auto found = read_.find(file); found != read_.end()) return found->second.get();
  if (wanted_.insert(file).second) changed_.notify_one();
  return nullptr;
}

bool Waves::Tick() {
  const std::scoped_lock lock(lock_);
  return std::exchange(more_, false);
}

void Waves::Keep(const std::set<juce::File>& files) {
  const std::scoped_lock lock(lock_);
  std::erase_if(read_, [&](const auto& each) {
    return each.second == nullptr || !files.contains(each.first);
  });
  std::erase_if(wanted_, [&](const auto& file) { return !files.contains(file); });
}

void Waves::Read() {
  for (;;) {
    juce::File file;
    {
      std::unique_lock lock(lock_);
      changed_.wait(lock, [&] { return ends_ || !wanted_.empty(); });
      if (ends_) return;
      file = *wanted_.begin();
    }
    juce::String error;
    std::shared_ptr<const Peaks> peaks;
    if (const auto reader = engine::OpenSound(file, error))
      peaks = std::make_shared<Peaks>(*reader, [&] {
        const std::scoped_lock lock(lock_);
        return ends_ || !wanted_.contains(file);
      });
    const std::scoped_lock lock(lock_);
    if (wanted_.erase(file) == 0) continue;
    more_ |= peaks != nullptr;
    read_[file] = std::move(peaks);
  }
}

}  // namespace studio
