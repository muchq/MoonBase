#ifndef DOMAINS_MEDIA_LIBS_ENGINE_HELPER_H
#define DOMAINS_MEDIA_LIBS_ENGINE_HELPER_H

#include <optional>

namespace engine {

// What main does first in an app that gives Engine, Exporter and Scanner its own program: if one of
// them started it, does what they want and returns its exit code.
std::optional<int> Help(int argc, char** argv);

}  // namespace engine

#endif
