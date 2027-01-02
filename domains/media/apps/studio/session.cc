#include "domains/media/apps/studio/session.h"

#include <algorithm>
#include <chrono>
#include <utility>

#include "domains/media/libs/engine/job.h"
#include "domains/media/libs/engine/sound_file.h"

namespace studio {
namespace {

using State = engine::Engine::State;

project::Project Blank() { return {{{.name = "Track 1", .instrument = {}}}}; }

// Whether what goes by `id` would go on with the plug-in that it has.
bool Stays(const project::Project& song, int id, const project::Project& next) {
  const auto* const now = project::PluginOf(song, id);
  const auto* const then = project::PluginOf(next, id);
  return now && then ? now->SameAs(*then) : now == then;
}

bool SameNotes(const project::Project& last, const project::Project& song, int track) {
  const auto* const was = project::Find(last, track);
  const auto* const now = project::Find(song, track);
  return was && now && was->clips == now->clips && was->places == now->places;
}

juce::String NewName(const project::Project& song, const juce::String& kind) {
  for (int number = 1;; ++number)
    if (const auto name = kind + " " + juce::String(number);
        std::ranges::count(song.tracks, name, &project::Track::name) == 0)
      return name;
}

// To a bus that is there and doesn't come back.
bool CanGo(const project::Project& song, int track, int to) {
  const auto* const from = project::Find(song, track);
  const auto* const bus = project::Find(song, to);
  return bus != nullptr && bus->bus && !(from && from->mover) && !project::Reaches(song, to, track);
}

// A step needs no settings, as a plug-in that comes back has its last ones. Those could be large,
// and different for each step.
project::Project WithoutSettings(project::Project song) {
  project::ForEachPlugin(song, [](int, auto& plugin) { plugin.settings = {}; });
  return song;
}

}  // namespace

Session::Session(const juce::File& program, juce::File untitled, const engine::Choice& choice)
    : untitled_(std::move(untitled)), song_(Blank()), engine_(program, choice) {
  engine_.on_change = [this] { on_change(); };
  engine_.on_settings = [this](int track, bool drifted, int turn) { Take(track, drifted, turn); };
  engine_.on_touched = [this](int track, const std::string& parameter) {
    on_touched(track, parameter);
  };
  engine_.on_undo = [this](bool again) { again ? Redo() : Undo(); };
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
  tried_send_ = {};
  sounds_.clear();
  files_.clear();
  last_id_ = 0;
  const auto last = place();
  const bool drop = changed_ && ours_;
  engine_.StopSong();
  for (const auto& track : song_.tracks) engine_.Remove(track.id);
  project::ForEachPlugin(song_, [&](int id, const auto&) { engine_.Remove(id); });
  song_ = std::move(song);
  ++songs_;
  track_ = song_.tracks.empty() ? 0 : song_.tracks[0].id;
  main_ = false;
  folder_ = std::move(folder);
  changed_ = changed;
  kept_ = true;  // Either it is saved, or this is what was kept.
  trouble_.clear();
  if (drop && !(changed && place() == last)) project::DropAutosave(last);  // Or it is this song's.
  if (last == untitled_) project::DropSounds(last);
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
  if (place() == untitled_) project::DropSounds(untitled_);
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
    auto saved = project::CopySounds(SoundsToKeep(), place(), folder);
    if (saved.wasOk()) saved = project::Save(song_, folder);
    if (saved.wasOk()) {
      const auto last = place();
      if (folder != last && ours_) project::DropAutosave(last);
      if (folder != last && last == untitled_) project::DropSounds(last);
      ours_ = true;
      folder_ = folder;
      changed_ = false;
      kept_ = true;
      trouble_.clear();
      TellSounds();
    } else if (folder == place()) {
      ours_ = project::HasAutosave(folder);  // As it can be all but saved.
    }
    on_change();
    done(saved);
  });
}

void Session::Tick() {
  Autosave();
  LookForSounds();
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

void Session::SetInstalled(const juce::Array<juce::PluginDescription>& plugins, bool scanning) {
  installed_.clear();
  for (const auto& plugin : plugins) installed_.addType(plugin);
  const bool last = !looked_ && !scanning;
  looked_ = !scanning;
  Load();
  if (last && std::ranges::any_of(engine_.tracks(), [this](const auto& each) {
        return Instead(each.first).has_value();
      }))
    Fetch([this] {
      std::vector<int> loaded;
      for (const auto& [id, track] : engine_.tracks()) loaded.push_back(id);
      for (const int id : loaded)
        if (const auto plugin = Instead(id))
          engine_.Set(id, *plugin, *project::PluginOf(song_, id)->settings);
      on_change();
    });
  on_change();
}

std::optional<juce::PluginDescription> Session::Instead(int id) const {
  const auto* const wanted = project::PluginOf(song_, id);
  if (wanted == nullptr) return {};
  const auto which = Which(*wanted);
  const auto& file = engine_.tracks().at(id).plugin.fileOrIdentifier;
  return which && which->fileOrIdentifier != file ? which : std::nullopt;
}

void Session::Hide(const juce::PluginDescription& plugin, bool hide) {
  const auto which = plugin.createIdentifierString();
  hidden.removeString(which);
  if (hide) hidden.add(which);
  on_change();
}

juce::String Session::NoEffects() const {
  return looked_ ? "No effects found" : "Scanning plug-ins";
}

juce::String Session::NoInstruments() const {
  if (!looked_) return "Scanning plug-ins";
  return std::ranges::any_of(installed_.getTypes(), &juce::PluginDescription::isInstrument)
             ? "All instruments are hidden"
             : "No instruments found";
}

juce::Array<juce::PluginDescription> Session::Instruments() const {
  return Those([](const auto& plugin) { return plugin.isInstrument; });
}

juce::Array<juce::PluginDescription> Session::Effects() const {
  return Those([](const auto& plugin) {
    // JUCE counts neither if it only reads what the plug-in says of itself.
    const bool counted = plugin.numInputChannels > 0 || plugin.numOutputChannels > 0;
    return !plugin.isInstrument &&
           (!counted || (plugin.numInputChannels > 0 && plugin.numOutputChannels > 0));
  });
}

juce::Array<juce::PluginDescription> Session::Others() const {
  return Those([](const auto& plugin) { return !plugin.isInstrument; });
}

juce::Array<juce::PluginDescription> Session::Those(
    bool (*wanted)(const juce::PluginDescription&)) const {
  juce::Array<juce::PluginDescription> those;
  for (const auto& plugin : installed_.getTypes())
    if (wanted(plugin) && !hidden.contains(plugin.createIdentifierString())) those.add(plugin);
  // Ours first.
  const auto place = [](const auto& plugin) {
    return std::pair(plugin.manufacturerName != "MuchQ", plugin.name.toLowerCase());
  };
  std::ranges::stable_sort(those, {}, place);
  return those;
}

void Session::Load() {
  project::ForEachPlugin(song_, [&](int id, const project::Plugin& wanted) {
    if (engine_.tracks().contains(id)) return;
    const auto plugin = Which(wanted);
    // One that is only like it may not be the best there is until all have been found.
    if (plugin && (looked_ || project::Describe(*plugin).SameAs(wanted)))
      engine_.Set(id, *plugin, *wanted.settings);
  });
}

std::optional<juce::PluginDescription> Session::Which(const project::Plugin& plugin) const {
  for (const auto& each : installed_.getTypes())
    if (each.createIdentifierString() == favourite && project::Describe(each).SameAs(plugin))
      return each;
  return project::Find(plugin, installed_);
}

void Session::Select(int track) {
  if (track == shown() || (track != engine::kMix && project::Find(song_, track) == nullptr)) return;
  main_ = track == engine::kMix;
  if (!main_ && std::exchange(track_, track) != track) engine_.Listen(track);
  on_change();
}

void Session::AddTrack() { AddTrackWith({}); }

void Session::AddAudioTrack() {
  Edit("Add Audio Track", [id = NewId()](auto& song) {
    song.tracks.push_back(
        {.name = NewName(song, "Audio"), .instrument = {}, .id = id, .audio = true});
  });
}

void Session::AddSounds(const std::vector<juce::File>& files, int on, engine::Tick at) {
  struct New {
    int track;
    project::Clip clip;
  };
  std::vector<New> all;
  juce::StringArray errors;
  const auto* const there = project::Find(song_, on);
  const bool apart = there == nullptr || !there->audio;
  for (const auto& file : files) {
    juce::String error;
    const auto reader = engine::OpenSound(file, error);
    if (reader == nullptr) {
      errors.add(error);
      continue;
    }
    project::Audio audio{{}, static_cast<double>(reader->lengthInSamples) / reader->sampleRate};
    if (const auto kept = project::KeepSound(file, place(), audio.file); kept.failed()) {
      errors.add(kept.getErrorMessage());
      continue;
    }
    all.push_back({apart ? NewId() : on,
                   {.id = NewId(),
                    .name = file.getFileNameWithoutExtension(),
                    .length = project::kShortestClip,
                    .audio = audio}});
  }
  if (!all.empty())
    Edit(
        "Add " + (all.size() == 1 ? all[0].clip.name : juce::String(all.size()) + " Audio Clips"),
        [all, apart, at](auto& song) {
          const engine::TempoMap tempo(song.tempo);
          auto next = at;
          for (const auto& [id, clip] : all) {
            if (apart)
              song.tracks.push_back({.name = clip.name, .instrument = {}, .id = id, .audio = true});
            auto* const track = project::Find(song, id);
            if (track == nullptr) return;
            const auto start = std::clamp<engine::Tick>(next, 0, project::kLongest - 1);
            const auto length =
                std::min(project::LengthOf(*clip.audio, start, tempo), project::kLongest - start);
            track->clips.push_back(clip);
            track->places.push_back({.clip = clip.id, .start = start, .length = length});
            if (!apart) next = start + length;
          }
        });
  if (!errors.isEmpty()) Refuse(errors.joinIntoString(", "));
}

bool Session::CanBounce(int id) const {
  const auto* const track = project::Find(song_, id);
  return track != nullptr && !track->mover && !track->places.empty();
}

void Session::SetBounced(const Bounce& bounce, const juce::String& file) {
  const auto* const from = project::Find(song_, bounce.track);
  if (from == nullptr) return;
  juce::String error;
  const auto reader = engine::OpenSound(project::SoundFile(place(), file), error);
  if (reader == nullptr) return Refuse(error);
  const project::Clip clip{
      .id = NewId(),
      .name = from->name,
      .length = project::kShortestClip,
      .audio =
          project::Audio{file, static_cast<double>(reader->lengthInSamples) / reader->sampleRate}};
  const engine::TempoMap tempo(song_.tempo);
  // From its start, as one from the middle of its file would fade in. Past what was bounced only
  // while it rings, as the song would get longer with each bounce.
  project::Place at{.clip = clip.id, .start = bounce.clip ? bounce.clip->start : 0};
  const auto end = bounce.clip ? at.start + bounce.clip->length : project::EndOf(song_);
  const double whole =
      tempo.SecondsAt(static_cast<double>(end)) - tempo.SecondsAt(static_cast<double>(at.start));
  const double heard =
      std::min(engine::LoudUntil(*reader, whole, engine::kQuiet), clip.audio->seconds);
  at.length =
      std::min(project::LengthOf({file, heard}, at.start, tempo), project::kLongest - at.start);
  const int id = NewId();
  const bool solo = !bounce.in_place && soloed(bounce.track);
  Edit(bounce.clip ? juce::String("Bounce Clip") : "Bounce " + from->name,
       [bounce, clip, at, id](auto& song) {
         const auto track = std::ranges::find(song.tracks, bounce.track, &project::Track::id);
         if (track == song.tracks.end()) return;
         auto bounced = *track;
         bounced.instrument = {};
         bounced.effects.clear();
         bounced.audio = true;
         bounced.clips = {clip};
         bounced.places = {at};
         if (bounce.in_place) return void(*track = std::move(bounced));
         bounced.id = id;
         bounced.name += " Bounce";
         bounce.clip ? project::RemovePlace(*track, *bounce.clip) : void(track->mix.mute = true);
         song.tracks.insert(track + 1, std::move(bounced));
       });
  if (solo && project::Find(song_, id) != nullptr) Solo(id, true);
}

void Session::AddTrackWith(const std::optional<project::Plugin>& instrument) {
  Edit("Add Track", [id = NewId(), instrument](auto& song) {
    song.tracks.push_back({.name = NewName(song, "Track"), .instrument = instrument, .id = id});
  });
}

void Session::DeleteTrack() {
  const auto* const gone = project::Find(song_, track_);
  if (gone == nullptr) return;
  Edit("Delete " + gone->name, [id = track_](auto& song) { project::Remove(song, id); });
}

void Session::Rename(int track, const juce::String& name) {
  if (const auto to = name.trim(); to.isNotEmpty())
    Edit("Rename Track", [track, to](auto& song) {
      if (auto* const each = project::Find(song, track)) each->name = to;
    });
}

void Session::AddBus(Feed feed) {
  Edit("Add Bus", [id = NewId(), from = track_, feed](auto& song) {
    int out = 0;
    if (auto* const track = project::Find(song, from); track && !track->mover) {
      if (feed == Feed::kOut) out = std::exchange(track->out, id);
      if (feed == Feed::kSend) track->sends.push_back({id, kFirstSend});
    }
    song.tracks.push_back(
        {.name = NewName(song, "Bus"), .instrument = {}, .id = id, .bus = true, .out = out});
  });
}

std::vector<int> Session::BusesFor(int track) const {
  std::vector<int> buses;
  for (const auto& each : song_.tracks)
    if (CanGo(song_, track, each.id)) buses.push_back(each.id);
  return buses;
}

std::vector<int> Session::HeardFrom(int track) const {
  const auto after = project::ReachedFrom(song_, {track});
  std::vector<int> tracks;
  for (const auto& each : song_.tracks)
    if (!after.contains(each.id)) tracks.push_back(each.id);
  return tracks;
}

void Session::SetOut(int from, int bus) {
  const auto* const track = project::Find(song_, from);
  const auto* const to = project::Find(song_, bus);
  if (track == nullptr || (bus != 0 && to == nullptr)) return;
  Edit("Route " + track->name + " to " + (to ? to->name : juce::String(kMain)),
       [id = from, bus](auto& song) {
         auto* const each = project::Find(song, id);
         if (each == nullptr || (bus != 0 && !CanGo(song, id, bus))) return;
         each->out = bus;
         std::erase_if(each->sends, [&](const auto& send) { return send.to == bus; });
       });
}

void Session::SetSend(int track, int bus, std::optional<double> level) {
  Edit("Change Send", [id = track, bus, level](auto& song) {
    auto* const each = project::Find(song, id);
    if (each == nullptr || each->out == bus || !CanGo(song, id, bus)) return;
    const auto send = std::ranges::find(each->sends, bus, &project::Send::to);
    if (!level)
      std::erase_if(each->sends, [&](const auto& one) { return one.to == bus; });
    else if (send == each->sends.end())
      each->sends.push_back({bus, *level});
    else
      send->level = *level;
  });
}

void Session::SetMover(bool mover) {
  const auto* const track = project::Find(song_, track_);
  if (track == nullptr) return;
  Edit("Use " + track->name + (mover ? " as Modulator" : " as Instrument"),
       [id = track_, mover](auto& song) { project::SetMover(song, id, mover); });
}

void Session::Follow(int track, bool on) {
  const auto* const mover = project::Find(song_, track_);
  if (mover == nullptr) return;
  Edit("Change " + mover->name + " MIDI Input", [id = track_, track, on](auto& song) {
    auto* const each = project::Find(song, id);
    if (each == nullptr || !each->mover || project::Find(song, track) == nullptr) return;
    std::erase(each->follows, track);
    if (on) each->follows.push_back(track);
  });
}

void Session::SetHears(int effect, int track) {
  EditEffect(
      "Change", effect,
      [track](const auto& song, auto&, auto found) {
        const int last = std::exchange(found->hears, track);
        if (project::Check(song).failed()) found->hears = last;  // It has gone meanwhile, say.
      },
      " Sidechain");
}

void Session::AddEffect(int track, const juce::PluginDescription& plugin) {
  if (project::EffectsOf(song_, track) == nullptr) return;
  Edit("Add " + plugin.name, [track, id = NewId(), plugin](auto& song) {
    if (auto* const effects = project::EffectsOf(song, track))
      effects->push_back({id, project::Describe(plugin)});
  });
}

void Session::EditEffect(const juce::String& what, int id, const ChangeEffect& change,
                         const juce::String& after) {
  const auto* const plugin = project::PluginOf(song_, id);
  if (plugin == nullptr) return;
  Edit(what + " " + plugin->name + after, [id, change](auto& song) {
    const auto look = [&](std::vector<project::Effect>& effects) {
      const auto found = std::ranges::find(effects, id, &project::Effect::id);
      if (found != effects.end()) change(song, effects, found);
      return found != effects.end();
    };
    if (look(song.effects)) return;
    for (auto& track : song.tracks)
      if (look(track.effects)) return;
  });
}

void Session::RemoveEffect(int effect) {
  EditEffect("Remove", effect, [](auto&, auto& effects, auto found) { effects.erase(found); });
}

void Session::MoveEffect(int effect, int by) {
  EditEffect("Move", effect, [by](auto&, auto& effects, auto found) {
    const auto from = found - effects.begin();
    const auto to = std::clamp<std::ptrdiff_t>(from + by, 0, std::ssize(effects) - 1);
    if (to < from)
      std::rotate(effects.begin() + to, found, found + 1);
    else
      std::rotate(found, found + 1, effects.begin() + to + 1);
  });
}

void Session::TurnEffect(int effect, bool on) {
  EditEffect(on ? "Enable" : "Bypass", effect, [on](auto&, auto&, auto found) { found->on = on; });
}

void Session::TryMix(int track, const engine::Mix& mix) {
  tried_ = {track, mix};
  TellMix(track, mix);
}

void Session::TrySend(int track, int bus, double level) {
  tried_send_ = {track, {bus, level}};
  TellMixes();  // As a track that goes nowhere else would be silent.
  TellChains();
}

void Session::StopTrying() {
  tried_ = {};
  const bool sent = std::exchange(tried_send_, {}).has_value();
  TellMixes();
  if (sent) TellChains();
}

void Session::TellMix(int track, engine::Mix mix) {
  if (const auto* const of = project::Find(song_, track))
    mix.mute |= !Opens(track, of->out) && std::ranges::none_of(of->sends, [&](const auto& send) {
      return Opens(track, send.to);
    }) && !(tried_send_ && tried_send_->first == track && Opens(track, tried_send_->second.to));
  engine_.SetMix(track, mix);
}

void Session::Solo(int track, bool on) {
  if (on == soloed(track)) return;
  on ? void(soloed_.insert(track)) : void(soloed_.erase(track));
  FollowSolos();
  TellMixes();
  TellChains();
  on_change();
}

void Session::FollowSolos() {
  solos_ = {};
  std::set<int> here;  // As one that was deleted may come back.
  for (const auto& track : song_.tracks)
    if (soloed(track.id) && !track.mover) here.insert(track.id);
  if (here.empty()) return;
  Solos solos{.after = project::ReachedFrom(song_, here, false), .before = {}, .listened = {}};
  for (const auto& track : song_.tracks)
    if (std::ranges::any_of(project::ReachedFrom(song_, {track.id}, false),
                            [&](int each) { return here.contains(each); }))
      solos.before.insert(track.id);
  std::set<int> ears;
  const auto listen = [&](const auto& effects) {
    for (const auto& effect : effects) ears.insert(effect.hears);
  };
  listen(song_.effects);
  for (const auto& track : song_.tracks) listen(track.effects);
  for (const auto& track : song_.tracks)
    if (track.bus && !solos.after.contains(track.id) &&
        std::ranges::any_of(project::ReachedFrom(song_, {track.id}, false),
                            [&](int each) { return ears.contains(each); }))
      solos.listened.insert(track.id);
  solos_ = std::move(solos);
}

bool Session::Passes(int from, int to) const {
  return !solos_ || solos_->after.contains(from) || solos_->before.contains(to);
}

bool Session::Opens(int from, int to) const {
  return Passes(from, to) || solos_->listened.contains(to);
}

bool Session::Silenced(const project::Track& track) const {
  return !Passes(track.id, track.out) && std::ranges::none_of(track.sends, [&](const auto& send) {
    return Passes(track.id, send.to);
  });
}

bool Session::heard(int id) const {
  if (const auto* const track = project::Find(song_, id); track && track->mover) return true;
  return project::IsHeard(song_, id, [this](int from, int to) { return Passes(from, to); });
}

void Session::TellMixes() {
  const auto tell = [this](int track, const engine::Mix& mix) {
    TellMix(track, tried_ && tried_->first == track ? tried_->second : mix);
  };
  tell(engine::kMix, song_.mix);
  for (const auto& track : song_.tracks) tell(track.id, track.mix);
}

void Session::SetMetronome(bool on) {
  if (on == timeline_.metronome) return;
  timeline_.metronome = on;
  engine_.SetTimeline(timeline_);
  on_change();
}

void Session::SetInstrument(const juce::PluginDescription& plugin) {
  if (no_instrument()) return;
  const auto* const chosen = project::Find(song_, track_);
  if (chosen == nullptr || !chosen->mover) favourite = plugin.createIdentifierString();
  if (track_ == 0) return AddTrackWith(project::Describe(plugin));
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
  Change("Load " + plugin.name, [id, plugin](auto& song) {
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
    if (next.tempo != song_.tempo) project::KeepPace(next);
    CarrySettings(next);
    const auto checked = project::Check(next);
    if (std::exchange(refusal_, checked.getErrorMessage()) != refusal_) on_change();
    return next == song_ || checked.failed() ? std::nullopt : std::optional(next);
  };
  leaving_ = {};
  const auto apply = [this, what, group](project::Project next) {
    const auto last = group != take_ ? undo_.rbegin()
                                     : std::find_if(undo_.rbegin(), undo_.rend(),
                                                    [](const auto& step) { return !step.sound; });
    const bool more = group != 0 && redo_.empty() && last != undo_.rend() && last->group == group;
    if (!more) undo_.push_back({what, group, WithoutSettings(song_)});
    redo_.clear();
    LimitSteps();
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
  const auto& next = from.back();
  Wait(next.sound ? std::set{next.sound->plugin} : Leaving(next.song), [this, &from, &to] {
    // What they still had to say can be the last step now, and nothing is left to do again.
    if (from.empty()) return;
    if (from.back().sound) return TurnBack(from, to);
    auto step = std::move(from.back());
    from.pop_back();
    to.push_back({step.what, step.group, WithoutSettings(song_)});
    Become(std::move(step.song));
  });
}

void Session::TurnBack(std::vector<Step>& from, std::vector<Step>& to) {
  auto step = std::move(from.back());
  from.pop_back();
  // It is there, as the step that took it out comes before this one.
  auto& settings = project::PluginOf(song_, step.sound->plugin)->settings;
  std::swap(settings, step.sound->settings);
  if (engine_.tracks().contains(step.sound->plugin)) engine_.Restore(step.sound->plugin, *settings);
  to.push_back(std::move(step));
  changed_ = true;
  kept_ = false;
  on_change();
}

bool Session::Turned(int id, const project::Settings& before, int turn) {
  const int group = -turn;  // Which none of NewGroup's is.
  // It goes on whatever edits there were meanwhile, as they have no part in how the plug-in sounds.
  if (redo_.empty() && std::ranges::count(undo_, group, &Step::group) > 0) return false;
  undo_.push_back({.what = "Change to " + project::PluginOf(song_, id)->name,
                   .group = group,
                   .sound = Sound{id, before}});
  redo_.clear();
  LimitSteps();
  Forget();
  return true;
}

void Session::LimitSteps() {
  if (undo_.size() > kMostSteps) undo_.erase(undo_.begin());
  size_t size = 0;
  for (auto step = undo_.end(); step != undo_.begin();) {
    --step;
    if (!step->sound) continue;
    size += step->sound->settings->getSize();
    if (size > most_settings && step + 1 != undo_.end()) step = undo_.erase(step);
  }
}

std::set<int> Session::Leaving(const project::Project& next) const {
  std::set<int> plugins;
  project::ForEachPlugin(song_, [&](int id, const auto&) {
    if (!Stays(song_, id, next)) plugins.insert(id);
  });
  return plugins;
}

void Session::Wait(const std::set<int>& plugins, std::function<void()> apply) {
  std::set<int> playing;
  for (const int id : plugins)
    if (const auto loaded = engine_.tracks().find(id);
        loaded != engine_.tracks().end() && loaded->second.state == State::kPlaying)
      playing.insert(id);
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
  project::ForEachPlugin(song_, [&](int id, const project::Plugin& plugin) {
    if (Stays(song_, id, next)) return;
    std::erase_if(gone_,
                  [&](const auto& gone) { return gone.first == id && gone.second.SameAs(plugin); });
    gone_.emplace_back(id, plugin);
  });
  CarrySettings(next);
  const auto last = std::exchange(song_, std::move(next));
  const auto came = std::ranges::find_if(
      song_.tracks, [&](const auto& track) { return project::Find(last, track.id) == nullptr; });
  if (came != song_.tracks.end()) {
    track_ = came->id;
    main_ = false;
  } else if (project::Find(song_, track_) == nullptr) {  // The one in its place, or the last.
    const auto place = std::ranges::find(last.tracks, track_, &project::Track::id);
    const auto at = static_cast<size_t>(place - last.tracks.begin());
    track_ = song_.tracks.empty() ? 0 : song_.tracks[std::min(at, song_.tracks.size() - 1)].id;
  }
  Forget();
  changed_ = true;
  kept_ = false;
  Tell(last);
  on_change();
}

void Session::Forget() {
  std::erase_if(gone_, [&](const auto& gone) {
    // A track may choose another instrument yet, but an effect is always the same one.
    const auto has = [&](const auto& song) {
      return project::Find(song, gone.first) || project::PluginOf(song, gone.first);
    };
    return !has(song_) && std::ranges::none_of(undo_, has, &Step::song) &&
           std::ranges::none_of(redo_, has, &Step::song);
  });
}

void Session::CarrySettings(project::Project& next) const {
  project::ForEachPlugin(next, [&](int id, project::Plugin& plugin) {
    if (const auto* const now = project::PluginOf(song_, id); now && now->SameAs(plugin)) {
      plugin.settings = now->settings;
      return;
    }
    for (const auto& [last, gone] : gone_)
      if (last == id && gone.SameAs(plugin)) plugin.settings = gone.settings;
  });
}

void Session::Tell(const project::Project& last) {
  // Before its effects, so that it isn't heard without them. A bus still has sound from others, so
  // its own go once none gets there.
  for (const auto& track : last.tracks)
    if (!project::Find(song_, track.id) || (track.instrument && !Stays(last, track.id, song_)))
      engine_.Remove(track.id);
  if (tried_ && project::MixOf(song_, tried_->first) == nullptr) tried_ = {};
  if (tried_send_ && !CanGo(song_, tried_send_->first, tried_send_->second.to)) tried_send_ = {};
  FollowSolos();
  // First, so that none is too loud as it comes.
  TellMixes();
  TellChains();
  project::ForEachPlugin(last, [&](int id, const auto&) {
    if (project::Find(last, id) == nullptr && !Stays(last, id, song_)) engine_.Remove(id);
  });
  TellCurves();
  TellSounds();
  Load();
  project::ForEachPlugin(song_, [&](int id, const auto&) { last_id_ = std::max(last_id_, id); });
  for (const auto& track : song_.tracks) {
    last_id_ = std::max(last_id_, track.id);
    for (const auto& clip : track.clips) last_id_ = std::max(last_id_, clip.id);
    const auto* const was = project::Find(last, track.id);
    if (!was || was->follows != track.follows || !SameNotes(last, song_, track.id) ||
        std::ranges::any_of(track.follows,
                            [&](int each) { return !SameNotes(last, song_, each); }) ||
        !Stays(last, track.id, song_))
      engine_.SetNotes(track.id, project::NotesOf(song_, track));
  }
  const engine::Timeline timeline{song_.tempo, project::LoopOf(song_), song_.meters,
                                  timeline_.metronome};
  if (std::exchange(timeline_, timeline) != timeline) engine_.SetTimeline(timeline);
  engine_.Listen(track_);
}

void Session::TellCurves() {
  const auto tell = [&](const std::vector<project::Effect>& effects) {
    for (const auto& effect : effects)
      engine_.SetCurves(effect.id, project::CurvesOf(effect.plugin));
  };
  tell(song_.effects);
  engine_.SetCurves(engine::kMix, project::CurvesOf(song_.curves));
  for (const auto& track : song_.tracks) {
    engine_.SetCurves(track.id, project::CurvesOf(track));
    tell(track.effects);
  }
}

void Session::TellChains() {
  engine::Chains chains;
  const auto add = [&](int owner, const std::vector<project::Effect>& effects) -> auto& {
    auto& chain = chains[owner];
    for (const auto& effect : effects) chain.links.push_back({effect.id, effect.on, effect.hears});
    return chain;
  };
  add(engine::kMix, song_.effects);
  for (const auto& track : song_.tracks) {
    auto& chain = add(track.id, track.effects);
    chain.bus = track.bus || track.audio;
    chain.signals = track.mover;
    chain.follows = track.follows;
    chain.out = {track.out == 0 ? engine::kMix : track.out,
                 Opens(track.id, track.out) ? 1.0f : 0.0f};
    auto sends = track.sends;
    if (tried_send_ && tried_send_->first == track.id) {
      const auto& tried = tried_send_->second;
      const auto there = std::ranges::find(sends, tried.to, &project::Send::to);
      if (there == sends.end()) {
        sends.push_back(tried);
      } else if (there->curve.empty()) {
        there->level = tried.level;
      }
    }
    for (const auto& send : sends)
      chain.sends.push_back(
          {send.to, Opens(track.id, send.to) ? project::GainOf(send) : 0.0f, send.curve});
  }
  engine_.SetChains(std::move(chains));
}

void Session::TellSounds() {
  bool other = std::erase_if(sounds_, [&](const auto& each) {
    const auto* const track = project::Find(song_, each.first);
    return track == nullptr || !track->audio;
  });
  for (const auto& track : song_.tracks) {
    if (!track.audio) continue;
    auto sounds = project::SoundsOf(track, place());
    auto& last = sounds_[track.id];
    if (last == sounds) continue;
    other = true;
    last = sounds;
    engine_.SetSounds(track.id, std::move(sounds));
  }
  if (other) LookForSounds();
}

void Session::LookForSounds() {
  std::map<juce::File, SoundFile> files;
  bool again = false;
  for (const auto& [track, sounds] : sounds_)
    for (const auto& sound : sounds) {
      if (files.contains(sound.file)) continue;
      SoundFile now{sound.file.getSize(), sound.file.getLastModificationTime()};
      const auto last = files_.find(sound.file);
      if (last != files_.end() && last->second.size == now.size && last->second.time == now.time) {
        files.insert(*last);
        continue;
      }
      juce::String why;
      now.reads = engine::OpenSound(sound.file, why) != nullptr;
      again |= now.reads && last != files_.end() && !last->second.reads;
      files.emplace(sound.file, now);
    }
  files_ = std::move(files);
  if (again) engine_.ReadSoundsAgain();
  juce::StringArray lost;
  for (const auto& [file, how] : files_)
    if (!how.reads) lost.add(file.getFileName());
  if (std::exchange(lost_, lost) != lost) on_change();
}

std::set<juce::String> Session::SoundsToKeep() const {
  std::set<juce::String> names;
  const auto add = [&](const project::Project& song) {
    for (const auto& track : song.tracks)
      for (const auto& clip : track.clips)
        if (clip.audio) names.insert(clip.audio->file);
  };
  add(song_);
  for (const auto* const steps : {&undo_, &redo_})
    for (const auto& step : *steps) add(step.song);
  return names;
}

const project::Plugin* Session::instrument() const {
  const auto* const track = project::Find(song_, track_);
  return track == nullptr || !track->instrument ? nullptr : &*track->instrument;
}

void Session::Take(int id, bool drifted, int turn) {
  auto* const plugin = project::PluginOf(song_, id);
  if (plugin == nullptr) return;
  const auto& settings = engine_.tracks().at(id).settings;
  auto& now = plugin->settings;
  if (settings == *now) return;
  // The first ones of a plug-in that had none are how it starts, which nobody chose.
  const auto before = std::exchange(now, settings);
  const bool first = before->isEmpty();
  if (first && !changed_) return;
  // They are saved with the song, but a knob that only followed its curve is no reason to ask.
  if (drifted) return;
  kept_ = false;
  const bool step = turn != 0 && !first && Turned(id, before, turn);
  // Drawing it all again each time that a knob moves would be too much.
  if (!std::exchange(changed_, true) || step) on_change();
}

juce::String Session::Alert() const {
  if (engine_.stopped()) return "Audio engine stopped";
  if (refusal_.isNotEmpty()) return refusal_;
  if (trouble_.isNotEmpty()) return "Autosave failed: " + trouble_;
  if (!lost_.isEmpty()) return "Can't read " + lost_.joinIntoString(", ");
  return {};
}

juce::String Session::Status() const {
  if (engine_.stopped()) return {};  // Alert says so.
  const auto heard_through = Through();
  for (const int id : heard_through)
    if (Lost(id)) return TroubleWith(id);
  if (!main_ && instrument() == nullptr && !no_instrument()) {
    if (Instruments().isEmpty()) return NoInstruments();
    return project::Find(song_, track_) ? "Choose an instrument" : "Add a track";
  }
  if (slow_) {
    // Whichever of them it is.
    const auto* const slow =
        asked_.size() == 1 ? project::PluginOf(song_, *asked_.begin()) : nullptr;
    return slow ? "Waiting for " + slow->name : "Waiting for plug-ins";
  }
  // What stops the sound comes before an effect that the sound goes past.
  if (const auto trouble = TroubleWith(shown()); trouble.isNotEmpty()) return trouble;
  for (const int id : heard_through)
    if (const auto loaded = engine_.tracks().find(id);
        loaded == engine_.tracks().end() ? !looked_ : loaded->second.state == State::kLoading)
      return (loaded == engine_.tracks().end() ? "Scanning for " : "Loading ") +
             project::PluginOf(song_, id)->name;
  if (!main_ && !heard(track_)) {
    const auto& track = *project::Find(song_, track_);
    if (track.mix.mute) return track.name + " is muted";
    const auto after = project::ReachedFrom(song_, {track_}, false);
    const auto muted = std::ranges::find_if(
        song_.tracks, [&](const auto& each) { return each.mix.mute && after.contains(each.id); });
    return track.name + " is silent: " +
           (Silenced(track) || muted == song_.tracks.end() ? "another track is soloed"
                                                           : muted->name + " is muted");
  }
  for (const int id : heard_through)
    if (const auto trouble = TroubleWith(id); trouble.isNotEmpty()) return trouble;
  return {};
}

std::vector<int> Session::Through() const {
  if (!main_ && project::Find(song_, track_) == nullptr) return {};
  std::vector<int> all;
  const auto add = [&](const std::vector<project::Effect>& effects) {
    for (const auto& effect : effects)
      if (effect.on) all.push_back(effect.id);
  };
  if (main_) return add(song_.effects), all;
  if (instrument() != nullptr) all.push_back(track_);
  if (project::Find(song_, track_)->mover) return all;
  for (const auto* at = project::Find(song_, track_); at != nullptr;
       at = project::Find(song_, at->out))
    add(at->effects);
  add(song_.effects);
  return all;
}

juce::String Session::TroubleWith(int id) const {
  const auto* const plugin = project::PluginOf(song_, id);
  if (plugin == nullptr) return {};
  const auto& name = plugin->name;
  const bool is_effect = project::Find(song_, id) == nullptr;
  const juce::String past = is_effect ? " (bypassed)" : "";
  const auto off = [&]() -> juce::String {
    if (!is_effect) return {};
    for (const auto& track : song_.tracks)
      if (std::ranges::find(track.effects, id, &project::Effect::id) != track.effects.end())
        return ". " + track.name + " is silent";
    return juce::String(". ") + kMain + " is silent";
  };
  const auto loaded = engine_.tracks().find(id);
  if (loaded == engine_.tracks().end())
    return looked_ ? name + " isn't installed" + past : juce::String();
  switch (loaded->second.state) {
    case State::kFailed:
      return loaded->second.lost ? name + " failed to load: " + loaded->second.error + off()
                                 : name + " failed to load" + past + ": " + loaded->second.error;
    case State::kCrashed:
      return name + " crashed" + off();
    case State::kHung:
      return name + " stopped responding" + off();
    case State::kLoading:
    case State::kPlaying:
      break;
  }
  return {};
}

bool Session::playing(int plugin) const {
  const auto loaded = engine_.tracks().find(plugin);
  return loaded != engine_.tracks().end() && loaded->second.state == State::kPlaying;
}

bool Session::off() const {
  return engine_.stopped() || std::ranges::any_of(Through(), [&](int id) { return IsOff(id); });
}

bool Session::Lost(int id) const {
  const auto loaded = engine_.tracks().find(id);
  return loaded != engine_.tracks().end() && loaded->second.lost &&
         loaded->second.state != State::kLoading;
}

bool Session::IsOff(int id) const {
  const auto loaded = engine_.tracks().find(id);
  return loaded != engine_.tracks().end() && loaded->second.state != State::kPlaying &&
         loaded->second.state != State::kLoading;
}

void Session::Refuse(const juce::String& why) {
  refusal_ = why;
  on_change();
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
  for (const int id : Through())
    if (IsOff(id)) engine_.TurnOn(id);
  on_change();
}

}  // namespace studio
