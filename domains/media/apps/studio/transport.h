#ifndef DOMAINS_MEDIA_APPS_STUDIO_TRANSPORT_H
#define DOMAINS_MEDIA_APPS_STUDIO_TRANSPORT_H

#include <juce_events/juce_events.h>

#include <functional>
#include <optional>

#include "domains/media/apps/studio/session.h"
#include "domains/media/apps/studio/take.h"

namespace studio {

// Plays the song and records onto it. For the message thread.
class Transport final : private juce::Timer {
 public:
  // The session must outlive this, which hears what is played on it.
  explicit Transport(Session& session);
  ~Transport() override;

  // It plays or records now, or no longer, or SetCountsIn.
  std::function<void()> on_change = [] {};

  void Play();
  void Stop();  // It stays where it is.
  void Toggle() { playing() ? Stop() : Play(); }
  // Starts to record, after a bar of clicks if it counts in. If the song plays already, from now
  // on, or no more.
  void Record();
  // Plays on from there, if it plays.
  void GoTo(engine::Tick tick);

  bool playing() const { return session_.engine().playing(); }
  bool recording() const { return take_.has_value(); }
  double position() const { return place_ ? *place_ : session_.engine().position(); }
  // The beats left before it begins.
  int count() const { return session_.engine().count(); }

  // Around the loop that there is, or the bars from here on if there is none.
  void SetLooping(bool on);
  bool looping() const { return Loop().has_value(); }
  static constexpr int kLoopBars = 4;
  engine::Loop Around() const;  // Those bars.

  // Whether Record does, when it starts the song.
  void SetCountsIn(bool on);
  bool counts_in() const { return counts_in_; }

  // Every kTickMs, by itself: writes what has been recorded, and stops that if the song has
  // stopped.
  void Tick();
  static constexpr int kTickMs = 50;

 private:
  void Start(bool count_in);
  void EndTake();
  void Write();
  std::optional<engine::Loop> Loop() const { return project::LoopOf(session_.song()); }
  void timerCallback() override { Tick(); }

  Session& session_;
  std::optional<double> place_ = 0;  // If the engine hasn't been there yet.
  std::optional<Take> take_;
  int group_ = 0;  // Of all that the last take edits.
  bool counts_in_ = true;
};

}  // namespace studio

#endif
