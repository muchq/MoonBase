#ifndef DOMAINS_MEDIA_LIBS_ENGINE_SOUND_LOADER_H
#define DOMAINS_MEDIA_LIBS_ENGINE_SOUND_LOADER_H

#include <chrono>
#include <condition_variable>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

#include "domains/media/libs/engine/recording.h"
#include "domains/media/libs/engine/sound.h"
#include "domains/media/libs/engine/sound_player.h"
#include "domains/media/libs/engine/sounds_ahead.h"
#include "domains/media/libs/engine/timeline.h"

namespace engine {

// Reads the files of the sounds that tracks play, each once however many have it, on a thread of
// its own. Of long ones it has only what follows the place of the song, where it was told to play
// from and the start of the loop, and what was just played.
class SoundLoader {
 public:
  // Gets what a track can play by now: as it is loaded, without what has yet to be read, and again
  // on that thread as each file comes. Never two at once. What can't be read is left out, and tried
  // again the next time that anything is loaded.
  using Set = std::function<void(int number, std::vector<PlacedSound> sounds)>;
  struct Times {
    // The longest that anything here waits for the disk. Once it took longer, only Prepare waits
    // until it has caught up, as there can be much to load at once.
    std::chrono::milliseconds patience{500};
    // How long what isn't near any more stays, as it can still play until all know of a change.
    std::chrono::milliseconds stays{3000};
  };
  // `where` is the place of the song, in ticks, on any thread.
  explicit SoundLoader(
      Set set, std::function<double()> where = [] { return 0.0; })
      : SoundLoader(std::move(set), std::move(where), Times()) {}
  SoundLoader(Set set, std::function<double()> where, Times times);
  ~SoundLoader();

  // All that `number` plays. On any thread. Waits for what it plays next. With the same again, it
  // reads long files anew, as those that were gone may be back.
  void Load(int number, std::vector<Sound> sounds);
  // What they are all to be played at. Nothing is read before this is known.
  void SetRate(double rate);
  // Before the song goes by it. Waits for what plays next.
  void SetTimeline(const Timeline& timeline);
  // Before the song plays from there. Waits for what it begins with.
  void Prepare(double from);

 private:
  void Read();
  void Place(int number);
  // With `lock_` held.
  std::optional<juce::File> NextFile() const;
  // The pieces that should be in memory, the most urgent first.
  std::vector<Ahead> Near() const;
  // Those that `seconds` from there need.
  std::vector<Ahead> From(double from, double seconds) const;
  // What this track has of files that are open.
  std::vector<PlacedSound> Placed(int number) const;
  // What these play next. So that an edit while the song plays leaves no gap.
  std::vector<Ahead> Next(const std::vector<PlacedSound>& sounds) const;
  void Wait(std::unique_lock<std::mutex>& lock, const std::function<std::vector<Ahead>()>& for_all);

  const Set set_;
  const std::function<double()> where_;
  const Times times_;
  std::mutex placing_;  // So that what each has last is the latest. Before `lock_`.
  std::mutex lock_;     // For these.
  std::condition_variable changed_, came_;
  std::map<int, std::vector<Sound>> wanted_;
  std::map<juce::File, std::shared_ptr<const Recording>> read_;  // Nothing for what can't be.
  std::map<int, std::vector<PlacedSound>> placed_;
  double rate_ = 0.0;
  TempoMap tempo_;
  std::optional<Loop> loop_;
  double from_ = 0.0;  // In seconds.
  bool ends_ = false, slow_ = false;
  std::thread thread_;
};

}  // namespace engine

#endif
