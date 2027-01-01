#ifndef DOMAINS_MEDIA_LIBS_ENGINE_SOUND_LOADER_H
#define DOMAINS_MEDIA_LIBS_ENGINE_SOUND_LOADER_H

#include <condition_variable>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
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
  // Calls `set` on that thread with what a track can play by now: at once without what has yet to
  // be read, and again as that comes. What can't be read is left out.
  using Set = std::function<void(int number, std::vector<PlacedSound> sounds)>;
  explicit SoundLoader(Set set);
  ~SoundLoader();

  // All that `number` plays. On any thread.
  void Load(int number, std::vector<Sound> sounds);
  // What they are all to be played at. Nothing is read before this is known.
  void SetRate(double rate);

 private:
  void Run();

  const Set set_;
  std::mutex lock_;  // For these.
  std::condition_variable changed_;
  std::map<int, std::vector<Sound>> wanted_;
  std::set<int> due_;  // Those that `set_` has yet to have.
  double rate_ = 0.0;
  bool ends_ = false;
  std::thread thread_;
};

}  // namespace engine

#endif
