#ifndef DOMAINS_MEDIA_LIBS_ENGINE_SOUND_LOADER_H
#define DOMAINS_MEDIA_LIBS_ENGINE_SOUND_LOADER_H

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

namespace engine {

// Reads the files of the sounds that tracks play, each once however many have it, on a thread of
// its own.
class SoundLoader {
 public:
  // Gets what a track can play by now: as it is loaded, without what has yet to be read, and again
  // on that thread as each file comes. Never two at once. What can't be read is left out, and tried
  // again the next time that anything is loaded.
  using Set = std::function<void(int number, std::vector<PlacedSound> sounds)>;
  explicit SoundLoader(Set set);
  ~SoundLoader();

  // All that `number` plays. On any thread.
  void Load(int number, std::vector<Sound> sounds);
  // What they are all to be played at. Nothing is read before this is known.
  void SetRate(double rate);

 private:
  void Read();
  void Place(int number);
  // The next to read. With `lock_` held.
  std::optional<juce::File> Next() const;

  const Set set_;
  std::mutex placing_;  // So that what each has last is the latest. Before `lock_`.
  std::mutex lock_;     // For these.
  std::condition_variable changed_;
  std::map<int, std::vector<Sound>> wanted_;
  std::map<juce::File, std::shared_ptr<const Recording>> read_;  // Nothing for what can't be.
  double rate_ = 0.0;
  bool ends_ = false;
  std::thread thread_;
};

}  // namespace engine

#endif
