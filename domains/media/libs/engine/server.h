#ifndef DOMAINS_MEDIA_LIBS_ENGINE_SERVER_H
#define DOMAINS_MEDIA_LIBS_ENGINE_SERVER_H

#include <functional>

#include "domains/media/libs/engine/rack.h"

namespace engine {

// What the program that Engine starts does, for as long as the app is there. `start` opens the
// sound: it calls Prepare, and from then on Play for each block, on a thread of its own.
// Returns only if no app started it.
int Serve(const std::function<void(Rack&)>& start);

}  // namespace engine

#endif
