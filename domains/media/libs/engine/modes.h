#ifndef DOMAINS_MEDIA_LIBS_ENGINE_MODES_H
#define DOMAINS_MEDIA_LIBS_ENGINE_MODES_H

namespace engine {

// The first argument of a program that this library starts.
inline constexpr char kEngineMode[] = "--engine";
inline constexpr char kRenderMode[] = "--render";
inline constexpr char kScanMode[] = "--scan";  // Then FORMAT PLUGIN REPORT SECONDS.

}  // namespace engine

#endif
