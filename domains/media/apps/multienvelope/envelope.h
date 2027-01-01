#ifndef DOMAINS_MEDIA_APPS_MULTIENVELOPE_ENVELOPE_H
#define DOMAINS_MEDIA_APPS_MULTIENVELOPE_ENVELOPE_H

#include "domains/media/apps/multienvelope/shape.h"

namespace multienvelope {

// A shape with how long it lasts.
struct Timed {
  Shape shape;
  float seconds;
};

struct Adsr {
  float attack_s = 0.01f;
  float decay_s = 0.3f;
  float sustain = 0.5f;  // 0..1
  float release_s = 0.3f;
  // -1..1, as a Point's.
  float attack_bend = 0.0f;
  float decay_bend = -0.5f;
  float release_bend = -0.5f;

  bool operator==(const Adsr&) const = default;
};

// Up to the top, down to the sustain, where it holds, and down to nothing.
Timed ShapeOf(const Adsr& adsr);

// Plays a shape once for a note, between 0 and 1: as far as the point it holds at while a
// key is down, and the rest once the keys are up. A shape that holds nowhere plays through,
// whatever the keys do. At rest it is where the shape ends.
//
// A note that interrupts a shape which starts where it rests, as an ADSR does, carries on from
// the first place before the hold that is at the level it had got to. Any other starts from
// its start. A release joins the rest of the shape over as long as that lasts.
class Envelope {
 public:
  // At rest, at once.
  void Reset();
  // A key goes down.
  void Strike(const Timed& timed, float sample_rate);
  // The last key comes up.
  void Release(const Timed& timed, float sample_rate);
  float Next(const Timed& timed, float sample_rate);

  // Which point of the shape it has passed, and how far it is to the next, as one number.
  // Under 0 at rest.
  float place() const;

 private:
  enum class Stage { kRest, kPlaying, kHolding };

  Stage stage_ = Stage::kRest;
  int point_ = 0;
  double along_ = 0.0;  // A float loses time over a long stretch.
  bool keys_ = false;
  float level_ = -1.0f;   // The last sample, or under 0 before there was one.
  float offset_ = 0.0f;   // Added to the shape since a release, and on its way to nothing.
  float closing_ = 0.0f;  // By how much each sample.
};

}  // namespace multienvelope

#endif
