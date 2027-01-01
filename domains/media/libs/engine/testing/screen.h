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
#include <utility>
#include <vector>

namespace engine::testing {

// A screen that nobody sees, for what this process and those that it starts show from now on.
class Screen {
 public:
  Screen() {
    // It would start again whenever the last window goes, and answer nobody meanwhile.
    server_.start("Xvfb -noreset -displayfd 1 -screen 0 1600x1200x24 -nolisten tcp",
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
  // How big the one with this title is, or 0 by 0.
  std::pair<int, int> SizeOf(const std::string& title) {
    std::pair<int, int> size;
    ForEach([&](Display* display, Window window, const std::string& its) {
      XWindowAttributes attributes;
      if (its == title && X11<decltype(XGetWindowAttributes)>("XGetWindowAttributes")(
                              display, window, &attributes) != 0)
        size = {attributes.width, attributes.height};
    });
    return size;
  }
  // The least and the most that a window manager lets the player make it.
  std::pair<std::pair<int, int>, std::pair<int, int>> LimitsOf(const std::string& title) {
    std::pair<std::pair<int, int>, std::pair<int, int>> limits;
    ForEach([&](Display* display, Window window, const std::string& its) {
      XSizeHints hints{};
      long given = 0;
      if (its == title && X11<decltype(XGetWMNormalHints)>("XGetWMNormalHints")(
                              display, window, &hints, &given) != 0)
        limits = {{hints.min_width, hints.min_height}, {hints.max_width, hints.max_height}};
    });
    return limits;
  }
  // As if the player had dragged a corner of it.
  void Resize(const std::string& title, int width, int height) {
    ForEach([&](Display* display, Window window, const std::string& its) {
      if (its == title)
        X11<decltype(XResizeWindow)>("XResizeWindow")(display, window, static_cast<unsigned>(width),
                                                      static_cast<unsigned>(height));
    });
  }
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
  // Types a key, by its name in X, into the one with this title.
  void Press(const std::string& title, const char* key) {
    ForEach([&](Display* display, Window window, const std::string& its) {
      if (its != title) return;
      XEvent event{};
      event.xkey.display = display;
      event.xkey.window = window;
      event.xkey.root = X11<decltype(XDefaultRootWindow)>("XDefaultRootWindow")(display);
      event.xkey.same_screen = True;
      event.xkey.keycode = X11<decltype(XKeysymToKeycode)>("XKeysymToKeycode")(
          display, X11<decltype(XStringToKeysym)>("XStringToKeysym")(key));
      for (const int type : {KeyPress, KeyRelease}) {
        event.type = type;
        X11<decltype(XSendEvent)>("XSendEvent")(display, window, True, KeyPressMask, &event);
      }
    });
  }
  // Holds a key of the keyboard down or lets go of it, for whatever window has the focus.
  void Hold(const char* key, bool down) {
    ForDisplay([&](Display* display) {
      const unsigned code = X11<decltype(XKeysymToKeycode)>("XKeysymToKeycode")(
          display, X11<decltype(XStringToKeysym)>("XStringToKeysym")(key));
      reinterpret_cast<int (*)(Display*, unsigned, int, unsigned long)>(
          fake_.getFunction("XTestFakeKeyEvent"))(display, code, down, 0);
      X11<decltype(XSync)>("XSync")(display, False);
    });
  }
  // Clicks with the mouse there, on whatever is in the one with this title at that place.
  void ClickInto(const std::string& title, int x, int y) {
    ForEach([&](Display* display, Window window, const std::string& its) {
      XWindowAttributes at;
      if (its != title ||
          X11<decltype(XGetWindowAttributes)>("XGetWindowAttributes")(display, window, &at) == 0)
        return;
      reinterpret_cast<int (*)(Display*, int, int, int, unsigned long)>(
          fake_.getFunction("XTestFakeMotionEvent"))(display, -1, at.x + x, at.y + y, 0);
      for (const int down : {True, False})
        reinterpret_cast<int (*)(Display*, unsigned, int, unsigned long)>(
            fake_.getFunction("XTestFakeButtonEvent"))(display, 1, down, 0);
      X11<decltype(XSync)>("XSync")(display, False);
    });
  }
  // Clicks this far into the one with this title.
  void Click(const std::string& title, int x, int y) {
    ForEach([&](Display* display, Window window, const std::string& its) {
      if (its != title) return;
      XEvent event{};
      event.xbutton.display = display;
      event.xbutton.window = window;
      event.xbutton.root = X11<decltype(XDefaultRootWindow)>("XDefaultRootWindow")(display);
      event.xbutton.same_screen = True;
      event.xbutton.x = x;
      event.xbutton.y = y;
      event.xbutton.button = Button1;
      for (const int type : {ButtonPress, ButtonRelease}) {
        event.type = type;
        X11<decltype(XSendEvent)>("XSendEvent")(display, window, True, ButtonPressMask, &event);
        event.xbutton.state = Button1Mask;
      }
    });
  }

 private:
  template <typename Function>
  Function* X11(const char* name) {
    return reinterpret_cast<Function*>(x11_.getFunction(name));
  }

  template <typename Visit>
  void ForDisplay(const Visit& visit) {
    auto* const display = X11<decltype(XOpenDisplay)>("XOpenDisplay")(nullptr);
    if (display == nullptr) throw std::runtime_error("the screen has gone");
    // One may close meanwhile.
    X11<decltype(XSetErrorHandler)>("XSetErrorHandler")([](Display*, XErrorEvent*) { return 0; });
    visit(display);
    X11<decltype(XCloseDisplay)>("XCloseDisplay")(display);
  }

  template <typename Visit>
  void ForEach(const Visit& visit) {
    ForDisplay([&](Display* display) { ForEach(display, visit); });
  }

  template <typename Visit>
  void ForEach(Display* display, const Visit& visit) {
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
  }

  juce::DynamicLibrary x11_{"libX11.so.6"}, fake_{"libXtst.so.6"};
  juce::ChildProcess server_;
  std::string before_;
};

}  // namespace engine::testing

#endif
