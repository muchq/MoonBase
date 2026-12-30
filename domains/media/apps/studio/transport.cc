#include "domains/media/apps/studio/transport.h"

#include <cmath>
#include <utility>

namespace studio {

Transport::Transport(Session& session) : session_(session) {
  session_.engine().on_played = [this](const auto& heard) {
    if (take_) take_->Hear(heard, Loop());
  };
  // Which stops the song itself.
  session_.on_leave = [this] {
    take_.reset();
    place_ = 0;
  };
  startTimer(kTickMs);
}

Transport::~Transport() {
  session_.engine().on_played = [](const auto&) {};
  session_.on_leave = [] {};
}

void Transport::Play() {
  if (!playing()) Start(false);
}

void Transport::Stop() {
  const double at = position();
  const int pass = session_.engine().pass();
  session_.engine().StopSong();
  EndTake(at, pass);
  on_change();
}

void Transport::Record() {
  if (take_) {
    EndTake(position(), session_.engine().pass());
    return on_change();
  }
  take_.emplace();
  ++takes_;
  playing() ? on_change() : Start(counts_in_);
}

void Transport::Start(bool count_in) {
  session_.engine().PlaySong(position(), count_in);
  place_ = {};
  on_change();
}

void Transport::GoTo(engine::Tick tick) {
  if (!playing()) {
    place_ = static_cast<double>(tick);
    return;
  }
  const double at = position();
  const int pass = session_.engine().pass();
  session_.engine().PlaySong(static_cast<double>(tick));
  if (take_) take_->End(at, pass, Loop());
}

void Transport::EndTake(double at, int pass) {
  if (!take_) return;
  take_->End(at, pass, Loop());
  Tick();
  take_.reset();
}

void Transport::Tick() {
  if (!take_) return;
  if (auto edit = take_->Write([&session = session_] { return session.NewId(); }))
    session_.Edit("recording", std::move(edit), takes_);
}

void Transport::SetCountsIn(bool on) {
  if (std::exchange(counts_in_, on) != on) on_change();
}

void Transport::SetLooping(bool on) {
  const engine::MeterMap meters(session_.song().meters);
  engine::Loop here;
  here.start = here.end = meters.BarAt(std::llround(position())).start;
  for (int i = 0; i < kLoopBars; ++i) here.end = meters.BarAt(here.end).end;
  session_.Edit(on ? "looping" : "turning the loop off", [on, here](auto& song) {
    song.loops = on;
    if (on && !song.loop) song.loop = here;
  });
}

std::optional<engine::Loop> Transport::Loop() const {
  return looping() ? session_.song().loop : std::nullopt;
}

}  // namespace studio
