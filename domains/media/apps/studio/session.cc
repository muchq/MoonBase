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
  Settle();
  StopWaiting();
  undo_.clear();
  redo_.clear();
  gone_.clear();
  last_id_ = 0;
  const auto last = place();
  const bool drop = changed_ && ours_;
  engine_.StopSong();
  for (const auto& track : song_.tracks) engine_.Remove(track.id);
  song_ = std::move(song);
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
  waits_ = choosing_ = false;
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
  engine_.Fetch(
      [this, done = std::move(done)] {
        --fetches_;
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
  if (!folder_ && !changed_ && !instrument()) StartWithOne();
  for (const auto& track : song_.tracks) {
    if (!track.instrument || engine_.tracks().contains(track.id)) continue;
    if (const auto plugin = Which(*track.instrument))
      engine_.Set(track.id, *plugin, *track.instrument->settings);
  }
}

std::optional<juce::PluginDescription> Session::Which(const project::Plugin& plugin) const {
  for (const auto& each : installed_.getTypes())
    if (each.createIdentifierString() == favourite && project::Describe(each).SameAs(plugin))
      return each;
  return project::Find(plugin, installed_);
}

void Session::StartWithOne() {
  const auto instruments = Instruments();
  if (instruments.isEmpty()) return;
  const auto favourite_one = std::ranges::find(
      instruments, favourite, [](const auto& each) { return each.createIdentifierString(); });
  Put(favourite_one == instruments.end() ? instruments.getFirst() : *favourite_one, song_);
}

void Session::Put(const juce::PluginDescription& plugin, project::Project& song) {
  if (song.tracks.empty()) {
    song.tracks = Blank().tracks;
    song.tracks[0].id = NewId();
  }
  song.tracks[0].instrument = project::Describe(plugin);
}

void Session::SetInstrument(const juce::PluginDescription& plugin) {
  favourite = plugin.createIdentifierString();
  if (choosing_ && next_.empty()) return Choose(plugin);
  if (!next_.empty() && next_.back().choice) next_.pop_back();
  Do({[this, plugin] { Choose(plugin); }, true});
  choosing_ = waits_ && next_.empty();
}

void Session::Choose(const juce::PluginDescription& plugin) {
  leaving_ = {};
  const auto loaded = engine_.tracks().find(track());
  if (loaded != engine_.tracks().end()) {
    if (loaded->second.plugin.isDuplicateOf(plugin)) return;
    if (instrument()->SameAs(project::Describe(plugin)))
      return Wait({track()}, [this, plugin] {
        engine_.Set(track(), plugin, *instrument()->settings);
        on_change();
      });
  }
  Change("choosing " + plugin.name, [this, plugin](auto& song) { Put(plugin, song); });
}

void Session::Edit(const juce::String& what, std::function<void(project::Project&)> change) {
  Do({[this, what, change = std::move(change)] { Change(what, change); }});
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

void Session::Change(const juce::String& what,
                     const std::function<void(project::Project&)>& change) {
  const auto made = [this, change] {
    auto next = song_;
    change(next);
    CarrySettings(next);
    const auto checked = project::Check(next);
    if (std::exchange(refusal_, checked.getErrorMessage()) != refusal_) on_change();
    return next == song_ || checked.failed() ? std::nullopt : std::optional(next);
  };
  leaving_ = {};
  const auto apply = [this, what](project::Project next) {
    undo_.push_back({what, WithoutSettings(song_)});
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
    to.push_back({step.what, WithoutSettings(song_)});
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
        waits_ = choosing_ = false;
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
  Load();
  for (const auto& track : song_.tracks) {
    last_id_ = std::max(last_id_, track.id);
    for (const auto& clip : track.clips) last_id_ = std::max(last_id_, clip.id);
    const auto* const was = project::Find(last, track.id);
    if (!was || was->clips != track.clips || was->places != track.places || !Stays(*was, song_))
      engine_.SetNotes(track.id, project::NotesOf(track));
  }
  const engine::Timeline timeline{song_.tempo, song_.loops ? song_.loop : std::nullopt};
  if (std::exchange(timeline_, timeline) != timeline) engine_.SetTimeline(timeline);
  engine_.Listen(track());
}

const project::Plugin* Session::instrument() const {
  return song_.tracks.empty() || !song_.tracks[0].instrument ? nullptr
                                                             : &*song_.tracks[0].instrument;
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
  const auto& name = plugin->name;
  const auto loaded = engine_.tracks().find(track());
  if (loaded == engine_.tracks().end())
    return looked_ ? name + " isn't installed. The song keeps its settings."
                   : "Looking for " + name;
  if (slow_) return "Waiting for " + name + "'s settings";
  switch (loaded->second.state) {
    case State::kLoading:
      return "Loading " + name;
    case State::kFailed:
      return name + " can't be loaded: " + loaded->second.error;
    case State::kCrashed:
      return name + " crashed, so it is off";
    case State::kHung:
      return name + " stopped answering, so it is off";
    case State::kPlaying:
      break;
  }
  if (refusal_.isNotEmpty()) return refusal_;
  return trouble_.isEmpty() ? juce::String()
                            : "This song can't be kept safe until it is saved: " + trouble_;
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

void Session::TurnOn() {
  if (engine_.stopped()) engine_.Start();
  if (off()) engine_.TurnOn(track());
  on_change();
}

}  // namespace studio
