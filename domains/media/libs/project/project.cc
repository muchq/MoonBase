#include "domains/media/libs/project/project.h"

#include <algorithm>
#include <concepts>
#include <memory>
#include <set>
#include <utility>

namespace project {
namespace {

// Goes up with any change to what is in the file, as an older app would lose what it can't read.
constexpr int kVersion = 2;

constexpr char kBend[] = "bend", kPressure[] = "pressure";

juce::File Saved(const juce::File& folder) { return folder.getChildFile("project.json"); }
juce::File Unsaved(const juce::File& folder) { return folder.getChildFile("autosave.json"); }
juce::File SettingsOf(const juce::File& folder) { return folder.getChildFile("settings"); }
juce::File FileOf(const Settings& settings, const juce::File& folder) {
  return SettingsOf(folder).getChildFile(settings.name() + ".bin");
}

bool IsName(const juce::String& text) {
  return text.length() == 32 && text.containsOnly("0123456789abcdef");
}

juce::Result Write(const void* data, size_t size, const juce::File& target) {
  const juce::TemporaryFile temporary(target);
  {
    juce::FileOutputStream out(temporary.getFile());
    if (out.openedOk()) out.write(data, size);
    out.flush();
    if (out.getStatus().failed()) return out.getStatus();
  }
  // On a full disk JUCE can write half of it and call that a success.
  if (temporary.getFile().getSize() != static_cast<juce::int64>(size) ||
      !temporary.overwriteTargetFileWithTemporary())
    return juce::Result::fail("Can't write " + target.getFullPathName());
  return juce::Result::ok();
}

juce::Result WriteSettings(const Project& project, const juce::File& folder) {
  for (const auto& track : project.tracks) {
    if (!track.instrument || track.instrument->settings.name().isEmpty()) continue;
    const auto& settings = track.instrument->settings;
    const auto file = FileOf(settings, folder);
    if (file.existsAsFile()) continue;
    if (const auto made = file.getParentDirectory().createDirectory(); made.failed()) return made;
    if (const auto written = Write(settings->getData(), settings->getSize(), file);
        written.failed())
      return written;
  }
  return juce::Result::ok();
}

juce::var ToJson(const Plugin& plugin) {
  auto json = std::make_unique<juce::DynamicObject>();
  json->setProperty("format", plugin.format);
  json->setProperty("name", plugin.name);
  json->setProperty("manufacturer", plugin.manufacturer);
  json->setProperty("id", juce::String::toHexString(plugin.id));
  json->setProperty("settings", plugin.settings.name());
  return json.release();
}

juce::var ToJson(const engine::Tempo& tempo) {
  auto json = std::make_unique<juce::DynamicObject>();
  json->setProperty("at", juce::int64{tempo.at});
  json->setProperty("bpm", tempo.bpm);
  return json.release();
}

juce::var ToJson(const Meter& meter) {
  auto json = std::make_unique<juce::DynamicObject>();
  json->setProperty("at", juce::int64{meter.at});
  json->setProperty("beats", meter.beats);
  json->setProperty("unit", meter.unit);
  return json.release();
}

juce::var ToJson(const engine::Loop& loop) {
  auto json = std::make_unique<juce::DynamicObject>();
  json->setProperty("start", juce::int64{loop.start});
  json->setProperty("end", juce::int64{loop.end});
  return json.release();
}

// Text, so that each is a line of the file.
juce::var ToJson(const engine::Note& note) {
  juce::String text;
  text << juce::int64{note.start} << ' ' << juce::int64{note.length} << ' ' << int{note.key} << ' '
       << int{note.velocity};
  return text;
}

juce::var ToJson(const Control& control) {
  juce::String text;
  text << juce::int64{control.at} << ' ';
  if (control.what == Control::kBend)
    text << kBend;
  else if (control.what == Control::kPressure)
    text << kPressure;
  else
    text << control.what;
  return text << ' ' << control.value;
}

juce::var ToJson(const Clip& clip);
juce::var ToJson(const Track& track);
template <typename T>
juce::var ToJson(const std::vector<T>& all) {
  juce::Array<juce::var> json;
  for (const auto& each : all) json.add(ToJson(each));
  return json;
}

juce::var ToJson(const Clip& clip) {
  auto json = std::make_unique<juce::DynamicObject>();
  json->setProperty("name", clip.name);
  json->setProperty("start", juce::int64{clip.start});
  json->setProperty("length", juce::int64{clip.length});
  json->setProperty("repeat", juce::int64{clip.repeat});
  json->setProperty("notes", ToJson(*clip.notes));
  json->setProperty("controls", ToJson(*clip.controls));
  return json.release();
}

juce::var ToJson(const Track& track) {
  auto json = std::make_unique<juce::DynamicObject>();
  json->setProperty("id", track.id);
  json->setProperty("name", track.name);
  if (track.instrument) json->setProperty("instrument", ToJson(*track.instrument));
  json->setProperty("clips", ToJson(track.clips));
  return json.release();
}

juce::var ToJson(const Project& project) {
  auto json = std::make_unique<juce::DynamicObject>();
  json->setProperty("version", kVersion);
  json->setProperty("tempo", ToJson(project.tempo));
  json->setProperty("meters", ToJson(project.meters));
  if (project.loop) json->setProperty("loop", ToJson(*project.loop));
  json->setProperty("tracks", ToJson(project.tracks));
  return json.release();
}

bool Read(const juce::var& json, juce::String& text) {
  text = json.toString();
  return json.isString();
}

bool Read(const juce::var& json, Plugin& plugin) {
  juce::String id, settings;
  if (!Read(json["format"], plugin.format) || !Read(json["name"], plugin.name) ||
      !Read(json["manufacturer"], plugin.manufacturer) || !Read(json["id"], id) ||
      !Read(json["settings"], settings))
    return false;
  if (id.isEmpty() || id.length() > 8 || !id.containsOnly("0123456789abcdef")) return false;
  plugin.id = id.getHexValue32();
  plugin.settings = {{}, settings};  // Only their name, for now.
  return true;
}

// What it reads may still be out of range: Valid says so for all of it.
template <std::integral Int>
bool Read(const juce::var& json, Int& number) {
  if (!json.isInt() && !json.isInt64()) return false;
  const auto read = static_cast<juce::int64>(json);
  number = static_cast<Int>(read);
  return number == read;
}

bool Read(const juce::var& json, double& number) {
  number = json;
  return json.isDouble() || json.isInt();
}

bool Read(const juce::var& json, engine::Tempo& tempo) {
  return Read(json["at"], tempo.at) && Read(json["bpm"], tempo.bpm);
}

bool Read(const juce::var& json, Meter& meter) {
  return Read(json["at"], meter.at) && Read(json["beats"], meter.beats) &&
         Read(json["unit"], meter.unit);
}

bool Read(const juce::var& json, engine::Loop& loop) {
  return Read(json["start"], loop.start) && Read(json["end"], loop.end);
}

template <std::integral Int>
bool Read(const juce::String& word, Int& number) {
  if (word.isEmpty() || !word.containsOnly("0123456789")) return false;
  const auto read = word.getLargeIntValue();
  number = static_cast<Int>(read);
  return number == read;
}

bool Read(const juce::var& json, engine::Note& note) {
  const auto words = juce::StringArray::fromTokens(json.toString(), " ", "");
  return json.isString() && words.size() == 4 && Read(words[0], note.start) &&
         Read(words[1], note.length) && Read(words[2], note.key) && Read(words[3], note.velocity);
}

bool Read(const juce::var& json, Control& control) {
  const auto words = juce::StringArray::fromTokens(json.toString(), " ", "");
  if (!json.isString() || words.size() != 3 || !Read(words[0], control.at) ||
      !Read(words[2], control.value))
    return false;
  if (words[1] == kBend) return control.what = Control::kBend, true;
  if (words[1] == kPressure) return control.what = Control::kPressure, true;
  return Read(words[1], control.what) && control.what < 128;
}

bool Read(const juce::var& json, Clip& clip);
bool Read(const juce::var& json, Track& track);
template <typename T>
bool Read(const juce::var& json, std::vector<T>& all) {
  const auto* const entries = json.getArray();
  if (entries == nullptr) return false;
  for (const auto& entry : *entries)
    if (!Read(entry, all.emplace_back())) return false;
  return true;
}

template <typename T>
bool Read(const juce::var& json, Shared<std::vector<T>>& shared) {
  std::vector<T> all;
  if (!Read(json, all)) return false;
  shared = std::move(all);
  return true;
}

bool Read(const juce::var& json, Clip& clip) {
  return Read(json["name"], clip.name) && Read(json["start"], clip.start) &&
         Read(json["length"], clip.length) && Read(json["repeat"], clip.repeat) &&
         Read(json["notes"], clip.notes) && Read(json["controls"], clip.controls);
}

bool Read(const juce::var& json, Track& track) {
  return Read(json["name"], track.name) &&
         (!json.hasProperty("instrument") || Read(json["instrument"], track.instrument.emplace()));
}

bool Read(const juce::var& json, int version, Project& project) {
  if (!Read(json["tracks"], project.tracks)) return false;
  for (size_t i = 0; i < project.tracks.size(); ++i) {
    auto& track = project.tracks[i];
    const auto& entry = json["tracks"][static_cast<int>(i)];
    if (version == 1)
      track.id = static_cast<int>(i) + 1;
    else if (!Read(entry["id"], track.id) || !Read(entry["clips"], track.clips))
      return false;
  }
  if (version == 1) return true;
  for (const auto& track : project.tracks)
    if (track.instrument && track.instrument->settings.name().isNotEmpty() &&
        !IsName(track.instrument->settings.name()))
      return false;
  return Read(json["tempo"], project.tempo) && Read(json["meters"], project.meters) &&
         (!json.hasProperty("loop") || Read(json["loop"], project.loop.emplace()));
}

bool Valid(engine::Tick at) { return at >= 0 && at <= kLongest; }

bool Valid(const engine::Tempo& tempo) {
  return Valid(tempo.at) && tempo.bpm >= engine::TempoMap::kSlowest &&
         tempo.bpm <= engine::TempoMap::kFastest;
}

bool Valid(const Meter& meter) {
  return Valid(meter.at) && meter.beats >= 1 && meter.beats <= 64 && meter.unit <= 64 &&
         juce::isPowerOfTwo(meter.unit);
}

bool Valid(const engine::Note& note) {
  return Valid(note.start) && Valid(note.length) && note.key < 128 && note.velocity >= 1 &&
         note.velocity < 128;
}

bool Valid(const Control& control) {
  const int most = control.what == Control::kBend ? 16383 : 127;
  return Valid(control.at) && control.what >= 0 && control.what <= Control::kPressure &&
         control.value >= 0 && control.value <= most;
}

bool Valid(const Clip& clip) {
  const auto valid = [](const auto& each) { return Valid(each); };
  return Valid(clip.start) && Valid(clip.length) && clip.length > 0 &&
         Valid(clip.start + clip.length) && (clip.repeat == 0 || clip.repeat >= kShortestRepeat) &&
         Valid(clip.repeat) && std::ranges::all_of(*clip.notes, valid) &&
         std::ranges::all_of(*clip.controls, valid);
}

// The first version had them as text.
bool ReadFirstSettings(Project& project) {
  for (auto& track : project.tracks) {
    if (!track.instrument || track.instrument->settings.name().isEmpty()) continue;
    juce::MemoryBlock bytes;
    {
      juce::MemoryOutputStream decoded(bytes, false);
      if (!juce::Base64::convertFromBase64(decoded, track.instrument->settings.name()))
        return false;
    }
    track.instrument->settings = std::move(bytes);
  }
  return true;
}

juce::Result ReadSettings(Project& project, const juce::File& folder) {
  for (auto& track : project.tracks) {
    if (!track.instrument || track.instrument->settings.name().isEmpty()) continue;
    auto& settings = track.instrument->settings;
    const auto file = FileOf(settings, folder);
    juce::MemoryBlock bytes;
    if (!file.loadFileAsData(bytes))
      return juce::Result::fail("Can't read " + file.getFullPathName());
    settings = {std::move(bytes), settings.name()};
  }
  return juce::Result::ok();
}

juce::Result Load(const juce::File& file, Project& project) {
  const auto folder = file.getParentDirectory();
  if (!file.existsAsFile())
    return juce::Result::fail("There is no project in " + folder.getFullPathName());
  const auto json = juce::JSON::parse(file);
  const int version = json["version"].isInt() ? static_cast<int>(json["version"]) : 0;
  if (version > kVersion)
    return juce::Result::fail("This project was saved by a newer version of the app");
  Project read;
  if (version < 1 || !Read(json, version, read) || !Valid(read) ||
      (version == 1 && !ReadFirstSettings(read)))
    return juce::Result::fail(file.getFullPathName() + " is damaged");
  if (version > 1)
    if (const auto all = ReadSettings(read, folder); all.failed()) return all;
  project = std::move(read);
  return juce::Result::ok();
}

// Deletes the settings that none of the projects in `folder` needs, those set aside among them.
void DropSettings(const juce::File& folder) {
  juce::Array<juce::File> files;
  for (const auto& file : SettingsOf(folder).findChildFiles(juce::File::findFiles, false, "*.bin"))
    if (IsName(file.getFileNameWithoutExtension())) files.add(file);
  if (files.isEmpty()) return;
  for (const auto& project : folder.findChildFiles(juce::File::findFiles, false, "*.json")) {
    const auto text = project.loadFileAsString();
    if (text.isEmpty()) return;  // It can't be read, so there is no telling.
    files.removeIf([&](const auto& file) {
      return text.contains("\"" + file.getFileNameWithoutExtension() + "\"");
    });
  }
  for (const auto& file : files) file.deleteFile();
}

juce::Result WriteUnsaved(const Project& project, const juce::File& folder) {
  if (const auto made = folder.createDirectory(); made.failed()) return made;
  // First, so that there is never a project without them.
  if (const auto written = WriteSettings(project, folder); written.failed()) return written;
  const auto text = juce::JSON::toString(ToJson(project)) + "\n";
  return Write(text.toRawUTF8(), text.getNumBytesAsUTF8(), Unsaved(folder));
}

}  // namespace

bool Valid(const Project& project) {
  const auto valid = [](const auto& each) { return Valid(each); };
  std::set<int> ids;
  for (const auto& track : project.tracks)
    if (track.id < 1 || track.id > kHighestId || !ids.insert(track.id).second ||
        !std::ranges::all_of(track.clips, valid))
      return false;
  const auto& loop = project.loop;
  return std::ranges::all_of(project.tempo, valid) && std::ranges::all_of(project.meters, valid) &&
         (!loop || (Valid(loop->start) && Valid(loop->end) && loop->end > loop->start));
}

const Track* Find(const Project& project, int track) {
  const auto found = std::ranges::find(project.tracks, track, &Track::id);
  return found == project.tracks.end() ? nullptr : &*found;
}

Track* Find(Project& project, int track) {
  return const_cast<Track*>(Find(std::as_const(project), track));
}

std::vector<engine::Note> NotesOf(const Track& track) {
  std::vector<engine::Note> all;
  for (const auto& clip : track.clips) {
    if (clip.notes->empty()) continue;
    const auto end = clip.start + clip.length;
    const auto turn = clip.repeat > 0 ? clip.repeat : clip.length;
    for (auto start = clip.start; start < end; start += turn) {
      const auto stop = std::min(start + turn, end);
      for (auto note : *clip.notes) {
        note.start += start;
        if (note.start >= stop) continue;
        note.length = std::min(note.length, stop - note.start);
        all.push_back(note);
      }
    }
  }
  return all;
}

Plugin Describe(const juce::PluginDescription& plugin) {
  return {plugin.pluginFormatName, plugin.name, plugin.manufacturerName, plugin.uniqueId, {}};
}

std::optional<juce::PluginDescription> Find(const Plugin& plugin,
                                            const juce::KnownPluginList& installed) {
  // JUCE's ID is a short hash, so another plug-in can have it too. One whose name or maker has
  // changed will do, unless two could be it.
  std::optional<juce::PluginDescription> changed;
  bool ambiguous = false;
  for (const auto& candidate : installed.getTypes()) {
    if (candidate.pluginFormatName != plugin.format || candidate.uniqueId != plugin.id) continue;
    const bool same_name = candidate.name == plugin.name;
    const bool same_maker = candidate.manufacturerName == plugin.manufacturer;
    if (same_name && same_maker) return candidate;
    if (!same_name && !same_maker) continue;
    if (!changed)
      changed = candidate;
    else if (candidate.name != changed->name ||
             candidate.manufacturerName != changed->manufacturerName)
      ambiguous = true;
  }
  return ambiguous ? std::nullopt : changed;
}

juce::Result Autosave(const Project& project, const juce::File& folder) {
  const auto written = WriteUnsaved(project, folder);
  if (written.wasOk()) DropSettings(folder);
  return written;
}

juce::Result Save(const Project& project, const juce::File& folder) {
  // At every moment one of the two files has all of the work, and neither is half written.
  if (const auto written = WriteUnsaved(project, folder); written.failed()) return written;
  if (!Unsaved(folder).replaceFileIn(Saved(folder)))
    return juce::Result::fail("Can't write " + Saved(folder).getFullPathName());
  DropSettings(folder);
  return juce::Result::ok();
}

juce::Result Open(const juce::File& folder, Project& project) {
  return Load(Saved(folder), project);
}

bool HasAutosave(const juce::File& folder) { return Unsaved(folder).existsAsFile(); }

juce::Result OpenAutosave(const juce::File& folder, Project& project) {
  return Load(Unsaved(folder), project);
}

void DropAutosave(const juce::File& folder) {
  Unsaved(folder).deleteFile();
  DropSettings(folder);
}

juce::File SetAsideAutosave(const juce::File& folder) {
  const auto kept = Unsaved(folder);
  const auto aside = folder.getNonexistentChildFile("Kept", ".json");
  return kept.moveFileTo(aside) ? aside : kept;
}

}  // namespace project
