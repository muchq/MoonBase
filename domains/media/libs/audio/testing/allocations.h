#ifndef DOMAINS_MEDIA_LIBS_AUDIO_TESTING_ALLOCATIONS_H
#define DOMAINS_MEDIA_LIBS_AUDIO_TESTING_ALLOCATIONS_H

#include <cstddef>

// Include this from one file of a test, as it defines functions.

// The linker sends every call to malloc and its kin through these: see
// plugin.bzl.
namespace {
thread_local bool counting = false;
thread_local int allocations = 0;
thread_local size_t bytes = 0;
}  // namespace

extern "C" {
void* __real_malloc(size_t size);
void* __real_calloc(size_t count, size_t size);
void* __real_realloc(void* old, size_t size);

void* __wrap_malloc(size_t size) {
  allocations += counting;
  bytes += counting ? size : 0;
  return __real_malloc(size);
}
void* __wrap_calloc(size_t count, size_t size) {
  allocations += counting;
  bytes += counting ? count * size : 0;
  return __real_calloc(count, size);
}
void* __wrap_realloc(void* old, size_t size) {
  allocations += counting;
  bytes += counting ? size : 0;
  return __real_realloc(old, size);
}
}

namespace audio::testing {

inline int AllocationsIn(const auto& work) {
  allocations = 0;
  bytes = 0;
  counting = true;
  work();
  counting = false;
  return allocations;
}

}  // namespace audio::testing

#endif
