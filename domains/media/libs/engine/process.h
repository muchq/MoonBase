#ifndef DOMAINS_MEDIA_LIBS_ENGINE_PROCESS_H
#define DOMAINS_MEDIA_LIBS_ENGINE_PROCESS_H

#include <juce_core/juce_core.h>
#include <sys/types.h>

#include <memory>
#include <optional>

#include "domains/media/libs/engine/board.h"
#include "domains/media/libs/engine/channel.h"

namespace engine {

// A program that calls Help, for as long as this is here.
class Process {
 public:
  // `mode` is kEngineMode or kRenderMode. Null if it can't be started.
  static std::unique_ptr<Process> Start(const juce::File& program, const char* mode);
  // Returns once it has gone.
  ~Process();
  Process(const Process&) = delete;
  Process& operator=(const Process&) = delete;

  Board& board() { return *board_; }
  Channel& channel() { return channel_; }

  // Makes it crash, so as to say where it was stuck.
  void Interrupt();

  // How it ended, as waitpid says it, if it has.
  std::optional<int> Status();

 private:
  Process(Board* board, int socket) : board_(board), channel_(socket) {}

  Board* const board_;
  Channel channel_;
  pid_t id_ = 0;
  std::optional<int> status_;
};

}  // namespace engine

#endif
