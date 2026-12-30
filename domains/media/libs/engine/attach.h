#ifndef DOMAINS_MEDIA_LIBS_ENGINE_ATTACH_H
#define DOMAINS_MEDIA_LIBS_ENGINE_ATTACH_H

#include "domains/media/libs/engine/board.h"

namespace engine {

// What a process that Process started does first. From then on it can run plug-ins, their windows
// too, and a crash says whose it was. Null if no app started it.
Board* Attach();

}  // namespace engine

#endif
