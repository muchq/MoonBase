#ifndef DOMAINS_MEDIA_APPS_MULTIENVELOPE_CHAOS_H
#define DOMAINS_MEDIA_APPS_MULTIENVELOPE_CHAOS_H

namespace multienvelope {

// Lorenz's weather: it circles one of two places, and crosses to the other when it
// likes. It is the same every time from where it starts, and never comes back to where
// it has been.
class Chaos {
 public:
  // Each `which` starts somewhere of its own, and so goes its own way.
  explicit Chaos(int which = 0) : which_(which) { Reset(); }

  // Back to where it started.
  void Reset();
  // Moves on by this many times round, about, and says how far across it is: -1..1.
  float Next(float turns);

 private:
  int which_;
  double x_, y_, z_;
};

}  // namespace multienvelope

#endif
