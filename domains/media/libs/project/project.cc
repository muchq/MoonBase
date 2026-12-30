#include "domains/media/libs/project/project.h"

#include <memory>
#include <utility>

namespace project {
namespace {

// Goes up with any change to what is in the file, as an older app would lose what it can't read.
constexpr int kVersion = 1;

juce::File Saved(const juce::File& folder) { return folder.getChildFile("project.json"); }
juce::File Unsaved(const juce::File& folder) { return folder.getChildFile("autosave.json"); }

juce::var ToJson(const Plugin& plugin) {
  auto json = std::make_unique<juce::DynamicObject>();
  json->setProperty("format", plugin.format);
  json->setProperty("name", plugin.name);
  json->setProperty("manufacturer", plugin.manufacturer);
  json->setProperty("id", juce::String::toHexString(plugin.id));
  json->setProperty("settings",
                    juce::Base64::toBase64(plugin.settings.getData(), plugin.settings.getSize()));
  return json.release();
}

juce::var ToJson(const Project& project) {
  juce::Array<juce::var> tracks;
  for (const auto& track : project.tracks) {
    auto json = std::make_unique<juce::DynamicObject>();
    json->setProperty("name", track.name);
    if (track.instrument) json->setProperty("instrument", ToJson(*track.instrument));
    tracks.add(json.release());
  }
  auto json = std::make_unique<juce::DynamicObject>();
  json->setProperty("version", kVersion);
  json->setProperty("tracks", tracks);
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
  juce::MemoryOutputStream decoded(plugin.settings, false);
  return juce::Base64::convertFromBase64(decoded, settings);
}

bool Read(const juce::var& json, Project& project) {
  const auto* tracks = json["tracks"].getArray();
  if (tracks == nullptr) return false;
  for (const auto& entry : *tracks) {
    Track track;
    if (!Read(entry["name"], track.name)) return false;
    if (entry.hasProperty("instrument") && !Read(entry["instrument"], track.instrument.emplace()))
      return false;
    project.tracks.push_back(std::move(track));
  }
  return true;
}

juce::Result Load(const juce::File& file, Project& project) {
  if (!file.existsAsFile())
    return juce::Result::fail("There is no project in " +
                              file.getParentDirectory().getFullPathName());
  const auto json = juce::JSON::parse(file);
  const auto version = json["version"];
  if (version.isInt() && static_cast<int>(version) > kVersion)
    return juce::Result::fail("This project was saved by a newer version of the app");
  Project read;
  if (!version.isInt() || !Read(json, read))
    return juce::Result::fail(file.getFullPathName() + " is damaged");
  project = std::move(read);
  return juce::Result::ok();
}

}  // namespace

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

juce::StringArray Missing(const Project& project, const juce::KnownPluginList& installed) {
  juce::StringArray names;
  for (const auto& track : project.tracks)
    if (track.instrument && !Find(*track.instrument, installed))
      names.addIfNotAlreadyThere(track.instrument->name);
  return names;
}

juce::Result Autosave(const Project& project, const juce::File& folder) {
  if (const auto made = folder.createDirectory(); made.failed()) return made;
  const auto text = juce::JSON::toString(ToJson(project)) + "\n";
  const auto target = Unsaved(folder);
  const juce::TemporaryFile temporary(target);
  const auto size = text.getNumBytesAsUTF8();
  {
    juce::FileOutputStream out(temporary.getFile());
    if (out.openedOk()) out.write(text.toRawUTF8(), size);
    out.flush();
    if (out.getStatus().failed()) return out.getStatus();
  }
  // On a full disk JUCE can write half of it and call that a success.
  if (temporary.getFile().getSize() != static_cast<juce::int64>(size) ||
      !temporary.overwriteTargetFileWithTemporary())
    return juce::Result::fail("Can't write " + target.getFullPathName());
  return juce::Result::ok();
}

juce::Result Save(const Project& project, const juce::File& folder) {
  // At every moment one of the two files has all of the work, and neither is half written.
  if (const auto written = Autosave(project, folder); written.failed()) return written;
  if (!Unsaved(folder).replaceFileIn(Saved(folder)))
    return juce::Result::fail("Can't write " + Saved(folder).getFullPathName());
  return juce::Result::ok();
}

juce::Result Open(const juce::File& folder, Project& project) {
  return Load(Saved(folder), project);
}

bool HasAutosave(const juce::File& folder) { return Unsaved(folder).existsAsFile(); }

juce::Result OpenAutosave(const juce::File& folder, Project& project) {
  return Load(Unsaved(folder), project);
}

void DropAutosave(const juce::File& folder) { Unsaved(folder).deleteFile(); }

}  // namespace project
