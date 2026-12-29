#include <unistd.h>

#include <cstdlib>

extern "C" {
__attribute__((visibility("default"))) bool ModuleEntry(void*) {
#ifdef CRASHES
  std::abort();
#else
  for (;;) pause();
#endif
}
__attribute__((visibility("default"))) bool ModuleExit() { return true; }
__attribute__((visibility("default"))) void* GetPluginFactory() { return nullptr; }
}
