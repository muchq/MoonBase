#include "domains/media/libs/engine/undo_keys.h"

#include <utility>

#if JUCE_LINUX
#include <X11/Xlib.h>
#include <X11/keysym.h>
#undef KeyPress  // X's, and not JUCE's.
#elif JUCE_MAC
#include <objc/message.h>
#include <objc/runtime.h>
#endif

namespace engine {

#if JUCE_LINUX

// By a connection of its own, as JUCE would read what comes on its.
class UndoKeys::Grab {
 public:
  Grab(juce::Component& window, const std::function<void(bool)>& on_undo)
      : on_undo_(on_undo), display_(X11<decltype(XOpenDisplay)>("XOpenDisplay")(nullptr)) {
    if (display_ == nullptr) return;
    const int key = X11<decltype(XKeysymToKeycode)>("XKeysymToKeycode")(display_, XK_z);
    const auto of = static_cast<Window>(reinterpret_cast<juce::pointer_sized_uint>(  // JUCE's way.
        window.getWindowHandle()));
    // Another program may have them, which X would end this one for.
    auto* const last = X11<decltype(XSetErrorHandler)>("XSetErrorHandler")(
        [](Display*, XErrorEvent*) { return 0; });
    for (const int shift : {0, ShiftMask})
      for (const int locks : {0, LockMask, Mod2Mask, LockMask | Mod2Mask})
        X11<decltype(XGrabKey)>("XGrabKey")(display_, key,
                                            static_cast<unsigned>(ControlMask | shift | locks), of,
                                            False, GrabModeAsync, GrabModeAsync);
    X11<decltype(XSync)>("XSync")(display_, False);
    X11<decltype(XSetErrorHandler)>("XSetErrorHandler")(last);
    fd_ = X11<decltype(XConnectionNumber)>("XConnectionNumber")(display_);
    juce::LinuxEventLoop::registerFdCallback(fd_, [this](int) { Read(); });
  }
  ~Grab() {
    if (display_ == nullptr) return;
    juce::LinuxEventLoop::unregisterFdCallback(fd_);
    X11<decltype(XCloseDisplay)>("XCloseDisplay")(display_);
  }

 private:
  void Read() {
    while (X11<decltype(XPending)>("XPending")(display_) > 0) {
      XEvent event;
      X11<decltype(XNextEvent)>("XNextEvent")(display_, &event);
      if (event.type == 2)  // X's KeyPress.
        on_undo_((event.xkey.state & ShiftMask) != 0);
    }
  }
  template <typename Function>
  Function* X11(const char* name) {
    return reinterpret_cast<Function*>(x11_.getFunction(name));
  }

  const std::function<void(bool)>& on_undo_;
  juce::DynamicLibrary x11_{"libX11.so.6"};
  Display* const display_;
  int fd_ = -1;
};

#else

class UndoKeys::Grab {};

#endif

UndoKeys::UndoKeys(juce::Component& window, std::function<void(bool)> on_undo)
    : window_(window), on_undo_(std::move(on_undo)) {
#if JUCE_LINUX
  grab_ = std::make_unique<Grab>(window_, on_undo_);
#endif
}

UndoKeys::~UndoKeys() = default;

#if JUCE_MAC
namespace {

template <typename Result, typename... Arguments>
Result Send(id to, const char* what, Arguments... arguments) {
  return reinterpret_cast<Result (*)(id, SEL, Arguments...)>(objc_msgSend)(
      to, sel_registerName(what), arguments...);
}

// Whether what is in the window has a use for the key that has just gone down.
bool GoesInside(juce::Component& window) {
  const auto app =
      Send<id>(reinterpret_cast<id>(objc_getClass("NSApplication")), "sharedApplication");
  const auto event = Send<id>(app, "currentEvent");
  const auto views = Send<id>(static_cast<id>(window.getWindowHandle()), "subviews");
  if (event == nullptr || views == nullptr) return false;
  for (unsigned long i = 0; i < Send<unsigned long>(views, "count"); ++i)
    if (Send<BOOL>(Send<id>(views, "objectAtIndex:", i), "performKeyEquivalent:", event) != NO)
      return true;
  return false;
}

}  // namespace
#endif

bool UndoKeys::Take(const juce::KeyPress& key) {
  const auto command = juce::ModifierKeys::commandModifier;
  const bool again = key == juce::KeyPress('z', command | juce::ModifierKeys::shiftModifier, 0);
  if (!again && key != juce::KeyPress('z', command, 0)) return false;
#if JUCE_MAC
  if (GoesInside(window_)) return true;
#endif
  on_undo_(again);
  return true;
}

}  // namespace engine
