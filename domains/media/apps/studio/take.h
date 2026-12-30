#ifndef DOMAINS_MEDIA_APPS_STUDIO_TAKE_H
#define DOMAINS_MEDIA_APPS_STUDIO_TAKE_H

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "domains/media/libs/engine/engine.h"
#include "domains/media/libs/project/project.h"

namespace studio {

// What is played by hand while the song records. Each track that plays any gets a clip of the bars
// that its notes are in, which grows as they end. Rounds of a loop add up.
class Take {
 public:
  // `loop` as it is now, if the song goes round one.
  void Hear(const engine::Engine::Heard& heard, const std::optional<engine::Loop>& loop);
  // Lets go of every key that is held, or of those on one track.
  void End(double tick, int pass, const std::optional<engine::Loop>& loop,
           std::optional<int> track = {});

  // An edit that adds the notes that have ended since the last one, or nothing if none have. It can
  // be made more than once, as Session::Edit may. What `new_id` uses must outlive it.
  std::function<void(project::Project&)> Write(std::function<int()> new_id);

 private:
  struct Held {
    engine::Tick start;
    int pass;
    std::uint8_t velocity;
    std::optional<engine::Loop> loop;  // As it was then.
  };
  void LetGo(int track, int key, double tick, int pass, const std::optional<engine::Loop>& loop);

  std::map<std::pair<int, int>, Held> held_;        // By track and key.
  std::map<int, std::vector<engine::Note>> ended_;  // By track.
  // The clip of each track, which the edits make.
  std::shared_ptr<std::map<int, int>> clips_ = std::make_shared<std::map<int, int>>();
};

}  // namespace studio

#endif
