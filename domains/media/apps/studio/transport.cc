#include "domains/media/apps/studio/transport.h"

#include <cmath>
#include <utility>

namespace studio {

Transport::Transport(Session& session) : session_(session) {
  session_.engine().on_played = [this](const auto& heard) {
    if (take_) take_->Hear(heard, Loop());
  };
  session_.engine().on_cut = [this](int track) {
    if (take_) take_->End(position(), session_.engine().pass(), Loop(), track);
  };
  // Which stops the song itself.
  session_.on_leave = [this] {
    take_.reset();
    place_ = 0;
  };
  session_.on_end_take = [this] {
    if (take_) Record();
  };
  startTimer(kTickMs);
}

Transport::~Transport() {
  session_.engine().on_played = [](const auto&) {};
  session_.engine().on_cut = [](int) {};
  session_.on_leave = [] {};
  session_.on_end_take = [] {};
}

void Transport::Play() {
  if (!playing()) Start(false);
}

void Transport::Stop() {
  session_.engine().StopSong();
  EndTake();
  on_change();
}

void Transport::Record() {
  session_.engine().TakePlayed();  // Which was before this.
  if (take_) {
    EndTake();
    return on_change();
  }
  const auto* const track = project::Find(session_.song(), session_.track());
  if (track && track->audio) return session_.Refuse("Audio tracks can't record yet");
  session_.Refuse({});
  take_.emplace();
  group_ = session_.NewTake();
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

void Transport::EndTake() {
  if (!take_) return;
  take_->End(position(), session_.engine().pass(), Loop());
  Write();
  take_.reset();
}

void Transport::Tick() {
  if (!take_) return;
  if (playing()) return Write();
  EndTake();
  on_change();
}

void Transport::Write() {
  if (auto edit = take_->Write([&session = session_] { return session.NewId(); }))
    session_.Edit("Record", std::move(edit), group_);
}

void Transport::SetCountsIn(bool on) {
  if (std::exchange(counts_in_, on) != on) on_change();
}

engine::Loop Transport::Around() const {
  const engine::MeterMap meters(session_.song().meters);
  engine::Loop here;
  here.start = here.end = meters.BarAt(std::llround(position())).start;
  for (int i = 0; i < kLoopBars; ++i) here.end = meters.BarAt(here.end).end;
  return here;
}

void Transport::SetLooping(bool on) {
  session_.Edit(on ? "Turn On Loop" : "Turn Off Loop", [on, here = Around()](auto& song) {
    song.loops = on;
    if (on && !song.loop) song.loop = here;
  });
}

}  // namespace studio
