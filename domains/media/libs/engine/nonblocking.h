#ifndef DOMAINS_MEDIA_LIBS_ENGINE_NONBLOCKING_H
#define DOMAINS_MEDIA_LIBS_ENGINE_NONBLOCKING_H

// After the parameters of what the audio thread calls: it may not allocate, lock or wait, nor may
// anything that it calls. --config=rtsan fails a test in which it does. Xcode's compiler may be
// too old to know it, so that only Linux looks.
#if defined(__has_cpp_attribute) && __has_cpp_attribute(clang::nonblocking)
#define ENGINE_NONBLOCKING [[clang::nonblocking]]
#else
#define ENGINE_NONBLOCKING
#endif

#if __has_feature(realtime_sanitizer)
extern "C" void __rtsan_disable();
extern "C" void __rtsan_enable();
#endif

namespace engine {

// Lets through what would fail such a test, for as long as it is there. Say why beside each.
class MayBlock {
 public:
#if __has_feature(realtime_sanitizer)
  MayBlock() { __rtsan_disable(); }
  ~MayBlock() { __rtsan_enable(); }
#else
  MayBlock() {}
#endif
  MayBlock(const MayBlock&) = delete;
  MayBlock& operator=(const MayBlock&) = delete;
};

}  // namespace engine

#endif
