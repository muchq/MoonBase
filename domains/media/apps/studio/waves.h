#ifndef DOMAINS_MEDIA_APPS_STUDIO_WAVES_H
#define DOMAINS_MEDIA_APPS_STUDIO_WAVES_H

#include <juce_audio_formats/juce_audio_formats.h>

#include <condition_variable>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <thread>
#include <vector>

namespace studio {

// How loud a sound file is all along, to draw it at any size without its samples.
class Peaks {
 public:
  // Reads all of it, unless `stops` says so first.
  Peaks(juce::AudioFormatReader& reader, const std::function<bool()>& stops);

  struct Range {
    float low = 0.0f, high = 0.0f;
    bool operator==(const Range&) const = default;
  };
  // The furthest that any channel goes between these, in seconds. No more than a little beside them
  // counts too.
  Range Between(double from, double to) const;

 private:
  static constexpr int kFinest = 256, kCoarser = 16;  // In samples, and how many go into the next.
  std::vector<std::vector<Range>> levels_{1};
  double rate_;
};

// Those of every file that is drawn, which a thread of its own reads. For the message thread.
class Waves {
 public:
  Waves();
  ~Waves();

  // Nothing until it has been read, which this asks for.
  const Peaks* Of(const juce::File& file);
  // Whether there are more than at the last time.
  bool Tick();
  // Forgets the others, and those that it couldn't read, as they may be back.
  void Keep(const std::set<juce::File>& files);

 private:
  void Read();

  std::mutex lock_;
  std::condition_variable changed_;
  std::map<juce::File, std::shared_ptr<const Peaks>> read_;  // Null if it can't be.
  std::set<juce::File> wanted_;
  bool more_ = false, ends_ = false;
  std::thread thread_;
};

}  // namespace studio

#endif
