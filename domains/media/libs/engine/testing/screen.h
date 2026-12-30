#ifndef DOMAINS_MEDIA_LIBS_ENGINE_TESTING_SCREEN_H
#define DOMAINS_MEDIA_LIBS_ENGINE_TESTING_SCREEN_H

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <juce_core/juce_core.h>

#include <algorithm>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <vector>

namespace engine::testing {

// A screen that nobody sees, for what this process and those that it starts show from now on.
class Screen {
 public:
  Screen() {
    server_.start("Xvfb -displayfd 1 -screen 0 1600x1200x24 -nolisten tcp",
                  juce::ChildProcess::wantStdOut);
    std::string number;  // It says which it got.
    for (char next; server_.readProcessOutput(&next, 1) == 1 && next != '\n';) number += next;
    if (number.empty()) throw std::runtime_error("Xvfb doesn't start");
    if (const char* const before = std::getenv("DISPLAY")) before_ = before;
    setenv("DISPLAY", (":" + number).c_str(), 1);
  }
  ~Screen() {
    setenv("DISPLAY", before_.c_str(), 1);
    server_.kill();
  }

  // The titles of the windows on it.
  std::vector<std::string> Titles() {
    std::vector<std::string> titles;
    ForEach([&](Display*, Window, const std::string& title) { titles.push_back(title); });
    return titles;
  }
  bool Shows(const std::string& title) { return std::ranges::count(Titles(), title) > 0; }
  // Presses the button that a window manager would draw, on the one with this title.
  void Close(const std::string& title) {
    ForEach([&](Display* display, Window window, const std::string& its) {
      if (its != title) return;
      XEvent event{};
      event.xclient.type = ClientMessage;
      event.xclient.window = window;
      event.xclient.message_type =
          X11<decltype(XInternAtom)>("XInternAtom")(display, "WM_PROTOCOLS", False);
      event.xclient.format = 32;
      event.xclient.data.l[0] = static_cast<long>(
          X11<decltype(XInternAtom)>("XInternAtom")(display, "WM_DELETE_WINDOW", False));
      X11<decltype(XSendEvent)>("XSendEvent")(display, window, False, NoEventMask, &event);
    });
  }

 private:
  template <typename Function>
  Function* X11(const char* name) {
    return reinterpret_cast<Function*>(x11_.getFunction(name));
  }

  template <typename Visit>
  void ForEach(const Visit& visit) {
    auto* const display = X11<decltype(XOpenDisplay)>("XOpenDisplay")(nullptr);
    if (display == nullptr) throw std::runtime_error("the screen has gone");
    // One may close meanwhile.
    X11<decltype(XSetErrorHandler)>("XSetErrorHandler")([](Display*, XErrorEvent*) { return 0; });
    Window root, parent, *windows = nullptr;
    unsigned count = 0;
    X11<decltype(XQueryTree)>("XQueryTree")(
        display, X11<decltype(XDefaultRootWindow)>("XDefaultRootWindow")(display), &root, &parent,
        &windows, &count);
    for (unsigned i = 0; i < count; ++i) {
      XWindowAttributes attributes;
      XTextProperty title{};
      if (X11<decltype(XGetWindowAttributes)>("XGetWindowAttributes")(display, windows[i],
                                                                      &attributes) == 0 ||
          attributes.map_state != IsViewable)
        continue;
      if (X11<decltype(XGetWMName)>("XGetWMName")(display, windows[i], &title) == 0) continue;
      visit(display, windows[i], reinterpret_cast<const char*>(title.value));
      X11<decltype(XFree)>("XFree")(title.value);
    }
    if (windows != nullptr) X11<decltype(XFree)>("XFree")(windows);
    X11<decltype(XCloseDisplay)>("XCloseDisplay")(display);
  }

  juce::DynamicLibrary x11_{"libX11.so.6"};
  juce::ChildProcess server_;
  std::string before_;
};

}  // namespace engine::testing

#endif
