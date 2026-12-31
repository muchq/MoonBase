#ifndef DOMAINS_MEDIA_LIBS_ENGINE_WATCHDOG_H
#define DOMAINS_MEDIA_LIBS_ENGINE_WATCHDOG_H

#include <optional>

namespace engine {

class Process;

// Notices when a process that runs plug-ins has died, or might as well have.
class Watchdog {
 public:
  // It has hung after this many calls of Look while in one block, or in anything else.
  Watchdog(Process& process, int longest_block, int patience)
      : process_(process), longest_block_(longest_block), patience_(patience) {}

  struct Death {
    int plugin;  // Or 0 if nobody is to blame.
    bool hung;
  };
  // At a steady pace.
  std::optional<Death> Look();

 private:
  // How long a thread has been in the same call.
  struct Watch {
    int Still(unsigned now);
    unsigned turns = 0;
    int still = 0;
  };

  Process& process_;
  const int longest_block_, patience_;
  Watch audio_, message_;
  bool interrupted_ = false;  // As it hung somewhere that it hadn't said.
};

}  // namespace engine

#endif
