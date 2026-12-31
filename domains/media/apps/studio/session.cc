#include "domains/media/apps/studio/session.h"

#include <algorithm>
#include <chrono>
#include <utility>

namespace studio {
namespace {

using State = engine::Engine::State;

project::Project Blank() { return {{{.name = "Track 1", .instrument = {}}}}; }

// Whether `track` would go on with the plug-in that it has.
bool Stays(const project::Track& track, const project::Project& next) {
  const auto* const now = project::Find(next, track.id);
  if (now == nullptr || !track.instrument || !now->instrument)
    return now != nullptr && !track.instrument && !now->instrument;
  return track.instrument->SameAs(*now->instrument);
}

// A step needs no settings, as a plug-in that comes back has its last ones. Those could be large,
// and different for each step.
project::Project WithoutSettings(project::Project song) {
  for (auto& track : song.tracks)
    if (track.instrument) track.instrument->settings = {};
  return song;
}

}  // namespace

Session::Session(const juce::File& program, juce::File untitled, const engine::Choice& choice)
    : untitled_(std::move(untitled)), song_(Blank()), engine_(program, choice) {
  engine_.on_change = [this] { on_change(); };
  engine_.on_settings = [this](int track) { Take(track); };
  Tell({});
  startTimer(kTickMs);
}

juce::String Session::name() const {
  return folder_ ? folder_->getFileNameWithoutExtension() : "Untitled";
}

void Session::New() { Replace(Blank(), std::nullopt, false); }

juce::Result Session::Open(const juce::File& folder) {
  project::Project song;
  const auto opened = project::Open(folder, song);
  if (opened.wasOk()) Replace(std::move(song), folder, false);
  return opened;
}

juce::Result Session::Recover(const juce::File& folder) {
  project::Project song;
  const auto opened = project::OpenAutosave(folder, song);
  if (opened.wasOk())
    Replace(std::move(song), folder == untitled_ ? std::nullopt : std::optional(folder), true);
  return opened;
}

void Session::Replace(project::Project song, std::optional<juce::File> folder, bool changed) {
  on_leave();
  Settle();
  StopWaiting();
  undo_.clear();
  redo_.clear();
  gone_.clear();
  soloed_.clear();
  tried_ = {};
  last_id_ = 0;
  const auto last = place();
  const bool drop = changed_ && ours_;
  engine_.StopSong();
  for (const auto& track : song_.tracks) engine_.Remove(track.id);
  song_ = std::move(song);
  ++songs_;
  track_ = song_.tracks.empty() ? 0 : song_.tracks[0].id;
  folder_ = std::move(folder);
  changed_ = changed;
  kept_ = true;  // Either it is saved, or this is what was kept.
  trouble_.clear();
  if (drop && !(changed && place() == last)) project::DropAutosave(last);  // Or it is this song's.
  ours_ = changed;
  Tell({});
  on_change();
}

void Session::StopWaiting() {
  waits_ = false;
  choosing_ = {};
  leaving_ = {};
  next_.clear();
  refusal_.clear();
}

void Session::Discard() {
  Settle();
  StopWaiting();
  if (std::exchange(changed_, false) && ours_) project::DropAutosave(place());
  kept_ = true;
}

void Session::Fetch(std::function<void()> done) {
  Ask(
      [this, done = std::move(done)] {
        if (waits_) return Fetch(done);  // For those that still do.
        done();
      },
      {});
}

void Session::Ask(std::function<void()> done, const std::set<int>& only) {
  ++fetches_;
  for (const auto& [track, loaded] : engine_.tracks())
    if (only.empty() || only.contains(track)) asked_.insert(track);
  engine_.Fetch(
      [this, done = std::move(done)] {
        if (--fetches_ == 0) asked_.clear();
        if (std::exchange(slow_, false)) on_change();
        done();
      },
      only);
}

void Session::Save(const juce::File& folder, std::function<void(juce::Result)> done) {
  Fetch([this, folder, done = std::move(done)] {
    Settle();
    const auto saved = project::Save(song_, folder);
    if (saved.wasOk()) {
      if (folder != place() && ours_) project::DropAutosave(place());
      ours_ = true;
      folder_ = folder;
      changed_ = false;
      kept_ = true;
      trouble_.clear();
    } else if (folder == place()) {
      ours_ = project::HasAutosave(folder);  // As it can be all but saved.
    }
    on_change();
    done(saved);
  });
}

void Session::Tick() {
  Autosave();
  if (fetches_ > 0 && !std::exchange(slow_, true)) on_change();
}

void Session::Autosave() {
  if (keeping_.valid()) {
    if (keeping_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    Kept(keeping_.get());
  }
  if (kept_ || (!ours_ && project::HasAutosave(place()))) return;
  kept_ = true;
  keeping_ = std::async(std::launch::async, [keep = keep, song = song_, folder = place()] {
    return keep(song, folder);
  });
}

void Session::Settle() {
  if (keeping_.valid()) Kept(keeping_.get());
}

void Session::Kept(const juce::Result& how) {
  if (how.wasOk())
    ours_ = true;
  else
    kept_ = false;
  if (std::exchange(trouble_, how.getErrorMessage()) != trouble_) on_change();
}

void Session::SetInstalled(const juce::Array<juce::PluginDescription>& plugins) {
  installed_.clear();
  for (const auto& plugin : plugins) installed_.addType(plugin);
  looked_ = true;
  // One that was begun before there were any.
  if (changed_) {
    GiveInstruments(song_);
    for (auto* const steps : {&undo_, &redo_})
      for (auto& step : *steps) GiveInstruments(step.song);
    kept_ = false;
  }
  Load();
  on_change();
}

juce::Array<juce::PluginDescription> Session::Instruments() const {
  juce::Array<juce::PluginDescription> instruments;
  for (const auto& plugin : installed_.getTypes())
    if (plugin.isInstrument) instruments.add(plugin);
  // Ours first.
  const auto place = [](const auto& plugin) {
    return std::pair(plugin.manufacturerName != "MuchQ", plugin.name.toLowerCase());
  };
  std::ranges::stable_sort(instruments, {}, place);
  return instruments;
}

void Session::Load() {
  if (!folder_ && !changed_) GiveInstruments(song_);
  for (const auto& track : song_.tracks) {
    if (!track.instrument || engine_.tracks().contains(track.id)) continue;
    if (const auto plugin = Which(*track.instrument))
      engine_.Set(track.id, *plugin, *track.instrument->settings);
  }
}

void Session::GiveInstruments(project::Project& song) const {
  if (const auto plugin = First())
    for (auto& track : song.tracks)
      if (!track.instrument) track.instrument = project::Describe(*plugin);
}

std::optional<juce::PluginDescription> Session::Which(const project::Plugin& plugin) const {
  for (const auto& each : installed_.getTypes())
    if (each.createIdentifierString() == favourite && project::Describe(each).SameAs(plugin))
      return each;
  return project::Find(plugin, installed_);
}

std::optional<juce::PluginDescription> Session::First() const {
  const auto instruments = Instruments();
  if (instruments.isEmpty()) return {};
  const auto found = std::ranges::find(
      instruments, favourite, [](const auto& each) { return each.createIdentifierString(); });
  return found == instruments.end() ? instruments.getFirst() : *found;
}

void Session::Select(int track) {
  if (track == track_ || project::Find(song_, track) == nullptr) return;
  track_ = track;
  engine_.Listen(track);
  on_change();
}

void Session::AddTrack() {
  const auto plugin = First();
  Edit("adding a track", [id = NewId(), plugin](auto& song) {
    song.tracks.push_back(
        {.name = "Track " + juce::String(song.tracks.size() + 1),
         .instrument = plugin ? std::optional(project::Describe(*plugin)) : std::nullopt,
         .id = id});
  });
}

void Session::DeleteTrack() {
  const auto* const gone = project::Find(song_, track_);
  if (gone == nullptr) return;
  Edit("deleting " + gone->name, [id = track_](auto& song) {
    std::erase_if(song.tracks, [&](const auto& track) { return track.id == id; });
  });
}

void Session::TryMix(int track, const engine::Mix& mix) {
  tried_ = {track, mix};
  TellMix(track, mix);
}

void Session::StopTrying() {
  tried_ = {};
  TellMixes();
}

void Session::TellMix(int track, engine::Mix mix) {
  mix.mute |= Silenced(track);
  engine_.SetMix(track, mix);
}

void Session::Solo(int track, bool on) {
  if (on == soloed(track)) return;
  on ? void(soloed_.insert(track)) : void(soloed_.erase(track));
  TellMixes();
  on_change();
}

bool Session::Silenced(int track) const {
  // One that was deleted may come back.
  return !soloed(track) &&
         std::ranges::any_of(song_.tracks, [&](const auto& each) { return soloed(each.id); });
}

bool Session::heard(int id) const {
  const auto* const track = project::Find(song_, id);
  return track != nullptr && !track->mix.mute && !Silenced(id);
}

void Session::TellMixes() {
  for (const auto& track : song_.tracks)
    TellMix(track.id, tried_ && tried_->first == track.id ? tried_->second : track.mix);
}

void Session::SetMetronome(bool on) {
  if (on == timeline_.metronome) return;
  timeline_.metronome = on;
  engine_.SetTimeline(timeline_);
  on_change();
}

void Session::SetInstrument(const juce::PluginDescription& plugin) {
  favourite = plugin.createIdentifierString();
  if (track_ == 0) return AddTrack();
  const int track = track_;
  if (choosing_ == track && next_.empty()) return Choose(track, plugin);
  if (!next_.empty() && next_.back().choice == track) next_.pop_back();
  Do({[this, track, plugin] { Choose(track, plugin); }, track});
  if (waits_ && next_.empty()) choosing_ = track;
}

void Session::Choose(int id, const juce::PluginDescription& plugin) {
  leaving_ = {};
  const auto loaded = engine_.tracks().find(id);
  if (loaded != engine_.tracks().end()) {
    if (loaded->second.plugin.isDuplicateOf(plugin)) return;
    const auto now = [this, id] { return project::Find(song_, id)->instrument; };
    if (now()->SameAs(project::Describe(plugin)))
      return Wait({id}, [this, id, plugin, now] {
        engine_.Set(id, plugin, *now()->settings);
        on_change();
      });
  }
  Change("choosing " + plugin.name, [id, plugin](auto& song) {
    if (auto* const track = project::Find(song, id)) track->instrument = project::Describe(plugin);
  });
}

void Session::Edit(const juce::String& what, std::function<void(project::Project&)> change,
                   int group) {
  Do({[this, what, change = std::move(change), group] { Change(what, change, group); }});
}

void Session::Undo() {
  Do({[this] { Move(undo_, redo_); }});
}

void Session::Redo() {
  Do({[this] { Move(redo_, undo_); }});
}

void Session::Do(Next next) {
  if (waits_) return next_.push_back(std::move(next));
  next.change();
}

void Session::Change(const juce::String& what, const std::function<void(project::Project&)>& change,
                     int group) {
  const auto made = [this, change] {
    auto next = song_;
    change(next);
    CarrySettings(next);
    const auto checked = project::Check(next);
    if (std::exchange(refusal_, checked.getErrorMessage()) != refusal_) on_change();
    return next == song_ || checked.failed() ? std::nullopt : std::optional(next);
  };
  leaving_ = {};
  const auto apply = [this, what, group](project::Project next) {
    const bool more = group != 0 && redo_.empty() && !undo_.empty() && undo_.back().group == group;
    if (!more) undo_.push_back({what, group, WithoutSettings(song_)});
    if (undo_.size() > kMostSteps) undo_.erase(undo_.begin());
    redo_.clear();
    Become(std::move(next));
  };
  auto next = made();
  if (!next) return;
  const auto leaving = Leaving(*next);
  if (leaving.empty()) return apply(std::move(*next));
  Wait(leaving, [made, apply] {
    if (auto latest = made()) apply(std::move(*latest));
  });
}

void Session::Move(std::vector<Step>& from, std::vector<Step>& to) {
  refusal_.clear();
  if (from.empty()) return on_change();
  Wait(Leaving(from.back().song), [this, &from, &to] {
    auto step = std::move(from.back());
    from.pop_back();
    to.push_back({step.what, step.group, WithoutSettings(song_)});
    Become(std::move(step.song));
  });
}

std::set<int> Session::Leaving(const project::Project& next) const {
  std::set<int> tracks;
  for (const auto& track : song_.tracks)
    if (!Stays(track, next)) tracks.insert(track.id);
  return tracks;
}

void Session::Wait(const std::set<int>& tracks, std::function<void()> apply) {
  std::set<int> playing;
  for (const int track : tracks)
    if (const auto loaded = engine_.tracks().find(track);
        loaded != engine_.tracks().end() && loaded->second.state == State::kPlaying)
      playing.insert(track);
  if (playing.empty()) return apply();
  leaving_ = std::move(apply);
  if (std::exchange(waits_, true)) return;
  Ask(
      [this] {
        waits_ = false;
        choosing_ = {};
        if (const auto change = std::exchange(leaving_, {})) change();
        while (!waits_ && !next_.empty()) {
          const auto next = std::move(next_.front());
          next_.erase(next_.begin());
          next.change();
        }
        on_change();
      },
      playing);
  on_change();
}

void Session::Become(project::Project next) {
  for (const auto& track : song_.tracks) {
    if (!track.instrument || Stays(track, next)) continue;
    std::erase_if(gone_, [&](const auto& gone) {
      return gone.first == track.id && gone.second.SameAs(*track.instrument);
    });
    gone_.emplace_back(track.id, *track.instrument);
  }
  CarrySettings(next);
  const auto last = std::exchange(song_, std::move(next));
  const auto came = std::ranges::find_if(
      song_.tracks, [&](const auto& track) { return project::Find(last, track.id) == nullptr; });
  if (came != song_.tracks.end()) {
    track_ = came->id;
  } else if (project::Find(song_, track_) == nullptr) {  // The one in its place, or the last.
    const auto place = std::ranges::find(last.tracks, track_, &project::Track::id);
    const auto at = static_cast<size_t>(place - last.tracks.begin());
    track_ = song_.tracks.empty() ? 0 : song_.tracks[std::min(at, song_.tracks.size() - 1)].id;
  }
  std::erase_if(gone_, [&](const auto& gone) {
    const auto has = [&](const auto& song) { return project::Find(song, gone.first) != nullptr; };
    return !has(song_) && std::ranges::none_of(undo_, has, &Step::song) &&
           std::ranges::none_of(redo_, has, &Step::song);
  });
  changed_ = true;
  kept_ = false;
  Tell(last);
  on_change();
}

void Session::CarrySettings(project::Project& next) const {
  for (auto& track : next.tracks) {
    if (!track.instrument) continue;
    const auto* const now = project::Find(song_, track.id);
    if (now && now->instrument && now->instrument->SameAs(*track.instrument)) {
      track.instrument->settings = now->instrument->settings;
      continue;
    }
    for (const auto& [id, plugin] : gone_)
      if (id == track.id && plugin.SameAs(*track.instrument))
        track.instrument->settings = plugin.settings;
  }
}

void Session::Tell(const project::Project& last) {
  for (const auto& track : last.tracks)
    if (!Stays(track, song_)) engine_.Remove(track.id);
  if (tried_ && project::Find(song_, tried_->first) == nullptr) tried_ = {};
  TellMixes();  // First, so that none is too loud as it comes.
  Load();
  for (const auto& track : song_.tracks) {
    last_id_ = std::max(last_id_, track.id);
    for (const auto& clip : track.clips) last_id_ = std::max(last_id_, clip.id);
    const auto* const was = project::Find(last, track.id);
    if (!was || was->clips != track.clips || was->places != track.places || !Stays(*was, song_))
      engine_.SetNotes(track.id, project::NotesOf(track));
  }
  const engine::Timeline timeline{song_.tempo, project::LoopOf(song_), song_.meters,
                                  timeline_.metronome};
  if (std::exchange(timeline_, timeline) != timeline) engine_.SetTimeline(timeline);
  engine_.Listen(track_);
}

const project::Plugin* Session::instrument() const {
  const auto* const track = project::Find(song_, track_);
  return track == nullptr || !track->instrument ? nullptr : &*track->instrument;
}

void Session::Take(int id) {
  auto* const track = project::Find(song_, id);
  if (track == nullptr || !track->instrument) return;
  const auto& settings = engine_.tracks().at(id).settings;
  auto& now = track->instrument->settings;
  if (settings == *now) return;
  // The first ones of a plug-in that had none are how it starts, which nobody chose.
  const bool first = now->isEmpty();
  now = settings;
  if (first && !changed_) return;
  kept_ = false;
  if (!std::exchange(changed_, true)) on_change();
}

juce::String Session::Status() const {
  const auto* const plugin = instrument();
  if (engine_.stopped()) return "The sound engine has stopped";
  if (!plugin) {
    if (!looked_) return "Looking for plug-ins";
    return Instruments().isEmpty() ? "No instruments are installed" : "Choose an instrument";
  }
  if (slow_) {
    // Whichever of them it is.
    const auto* const slow = asked_.size() == 1 ? project::Find(song_, *asked_.begin()) : nullptr;
    return slow && slow->instrument ? "Waiting for " + slow->instrument->name + "'s settings"
                                    : "Waiting for the plug-ins' settings";
  }
  if (const auto trouble = Trouble(track_); trouble.isNotEmpty()) return trouble;
  if (const auto loaded = engine_.tracks().find(track_);
      loaded == engine_.tracks().end() || loaded->second.state == State::kLoading)
    return (looked_ ? "Loading " : "Looking for ") + plugin->name;
  if (refusal_.isNotEmpty()) return refusal_;
  if (trouble_.isNotEmpty()) return "This song can't be kept safe until it is saved: " + trouble_;
  if (heard(track_)) return {};
  const auto& track = *project::Find(song_, track_);
  return track.name +
         (track.mix.mute ? " is muted" : " can't be heard, as another track is soloed");
}

juce::String Session::Trouble(int id) const {
  const auto* const track = project::Find(song_, id);
  if (track == nullptr || !track->instrument) return {};
  const auto& name = track->instrument->name;
  const auto loaded = engine_.tracks().find(id);
  if (loaded == engine_.tracks().end())
    return looked_ ? name + " isn't installed. The song keeps its settings." : juce::String();
  switch (loaded->second.state) {
    case State::kFailed:
      return name + " can't be loaded: " + loaded->second.error;
    case State::kCrashed:
      return name + " crashed, so it is off";
    case State::kHung:
      return name + " stopped answering, so it is off";
    case State::kLoading:
    case State::kPlaying:
      break;
  }
  return {};
}

bool Session::playing() const {
  const auto loaded = engine_.tracks().find(track());
  return loaded != engine_.tracks().end() && loaded->second.state == State::kPlaying;
}

bool Session::off() const {
  if (engine_.stopped()) return true;
  const auto loaded = engine_.tracks().find(track());
  return loaded != engine_.tracks().end() && loaded->second.state != State::kPlaying &&
         loaded->second.state != State::kLoading;
}

void Session::Play(const juce::MidiMessage& message) {
  int track = track_;
  const std::pair key{message.getChannel(), message.getNoteNumber()};
  if (message.isNoteOn()) held_[key] = track;
  if (message.isNoteOff())
    if (const auto held = held_.extract(key)) track = held.mapped();
  engine_.Play(track, message);
}

void Session::TurnOn() {
  if (engine_.stopped()) engine_.Start();
  if (off()) engine_.TurnOn(track());
  on_change();
}

}  // namespace studio
