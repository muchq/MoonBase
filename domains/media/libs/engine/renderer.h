#ifndef DOMAINS_MEDIA_LIBS_ENGINE_RENDERER_H
#define DOMAINS_MEDIA_LIBS_ENGINE_RENDERER_H

namespace engine {

// What the program that Exporter starts does: renders the one job that it is given. Returns only
// if no app started it.
int ServeRender();

}  // namespace engine

#endif
