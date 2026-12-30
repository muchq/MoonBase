#include "domains/media/apps/studio/session.h"

#include <algorithm>
#include <utility>

namespace studio {
namespace {

using State = engine::Engine::State;

project::Project Blank() { return {{{.name = "Track 1", .instrument = {}}}}; }

}  // namespace

Session::Session(const juce::File& program, juce::File untitled, const engine::Choice& choice)
    : untitled_(std::move(untitled)), song_(Blank()), engine_(program, choice) {
  engine_.on_change = [this] {
    Take();
    on_change();
  };
  engine_.Listen(kTrack);
  startTimer(kAutosaveMs);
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
  const auto last = place();
  const bool drop = changed_;
  for (int track = 1; track <= static_cast<int>(song_.tracks.size()); ++track)
    engine_.Remove(track);
  song_ = std::move(song);
  ++songs_;
  folder_ = std::move(folder);
  changed_ = changed;
  kept_ = true;  // Either it is saved, or this is what was kept.
  trouble_.clear();
  // Unless it is what was recovered. Before there was a change, it can only be from the last time.
  if (drop && !(changed && place() == last)) project::DropAutosave(last);
  Load();
  on_change();
}

void Session::Discard() {
  if (std::exchange(changed_, false)) project::DropAutosave(place());
  kept_ = true;
}

void Session::Fetch(std::function<void()> done) {
  engine_.Fetch([this, done = std::move(done)] {
    Take();
    done();
  });
}

void Session::Save(const juce::File& folder, std::function<void(juce::Result)> done) {
  Fetch([this, folder, done = std::move(done), song = songs_] {
    if (song != songs_) return;
    const auto saved = project::Save(song_, folder);
    if (saved.wasOk()) {
      if (folder != place()) project::DropAutosave(place());
      folder_ = folder;
      changed_ = false;
      kept_ = true;
      trouble_.clear();
    }
    on_change();
    done(saved);
  });
}

void Session::Autosave() {
  if (kept_) return;
  const auto kept = project::Autosave(song_, place());
  kept_ = kept.wasOk();
  if (std::exchange(trouble_, kept.getErrorMessage()) != trouble_) on_change();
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
  for (size_t i = 0; i < song_.tracks.size(); ++i) {
    const auto& instrument = song_.tracks[i].instrument;
    const int track = static_cast<int>(i) + 1;
    if (!instrument || engine_.tracks().contains(track)) continue;
    if (const auto plugin = project::Find(*instrument, installed_))
      engine_.Set(track, *plugin, instrument->settings);
  }
}

void Session::StartWithOne() {
  const auto instruments = Instruments();
  if (instruments.isEmpty()) return;
  const auto favourite_one = std::ranges::find(
      instruments, favourite, [](const auto& each) { return each.createIdentifierString(); });
  Put(favourite_one == instruments.end() ? instruments.getFirst() : *favourite_one);
}

void Session::Put(const juce::PluginDescription& plugin) {
  if (song_.tracks.empty()) song_ = Blank();
  song_.tracks[0].instrument = project::Describe(plugin);
}

void Session::SetInstrument(const juce::PluginDescription& plugin) {
  const auto loaded = engine_.tracks().find(kTrack);
  if (loaded != engine_.tracks().end() && loaded->second.plugin.isDuplicateOf(plugin)) return;
  Put(plugin);
  changed_ = true;
  kept_ = false;
  engine_.Set(kTrack, plugin, {});
  on_change();
}

std::optional<project::Plugin> Session::instrument() const {
  return song_.tracks.empty() ? std::nullopt : song_.tracks[0].instrument;
}

void Session::Take() {
  for (const auto& [track, loaded] : engine_.tracks()) {
    auto& instrument = song_.tracks[static_cast<size_t>(track) - 1].instrument;
    if (loaded.settings == instrument->settings) continue;
    // The first ones of a plug-in that had none are how it starts, which nobody chose.
    if (!instrument->settings.isEmpty()) {
      changed_ = true;
      kept_ = false;
    }
    instrument->settings = loaded.settings;
    if (changed_) kept_ = false;
  }
}

juce::String Session::Status() const {
  const auto plugin = instrument();
  if (engine_.stopped()) return "The sound engine has stopped";
  if (!plugin) {
    if (!looked_) return "Looking for plug-ins";
    return Instruments().isEmpty() ? "No instruments are installed" : "Choose an instrument";
  }
  const auto& name = plugin->name;
  const auto loaded = engine_.tracks().find(kTrack);
  if (loaded == engine_.tracks().end())
    return looked_ ? name + " isn't installed. The song keeps its settings."
                   : "Looking for " + name;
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
  return trouble_.isEmpty() ? juce::String()
                            : "This song can't be kept safe until it is saved: " + trouble_;
}

bool Session::playing() const {
  const auto loaded = engine_.tracks().find(kTrack);
  return loaded != engine_.tracks().end() && loaded->second.state == State::kPlaying;
}

bool Session::off() const {
  if (engine_.stopped()) return true;
  const auto loaded = engine_.tracks().find(kTrack);
  return loaded != engine_.tracks().end() && loaded->second.state != State::kPlaying &&
         loaded->second.state != State::kLoading;
}

void Session::TurnOn() {
  if (engine_.stopped()) engine_.Start();
  if (off()) engine_.TurnOn(kTrack);
  on_change();
}

}  // namespace studio
