#include "domains/media/libs/project/project.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <concepts>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/media/libs/engine/recording.h"

namespace project {
namespace {

// Goes up with any change to what is in the file, as an older app would lose what it can't read.
constexpr int kVersion = 9;

// In seconds. Less than a sample, and more than what is lost as a number is written and read.
constexpr double kInstant = 1e-9;

constexpr char kAudio[] = "audio";  // A folder.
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

// Through another file, so that it is never there in part.
juce::Result Copy(const juce::File& from, const juce::File& to) {
  if (const auto made = to.getParentDirectory().createDirectory(); made.failed()) return made;
  const juce::TemporaryFile temporary(to);
  if (!from.copyFileTo(temporary.getFile()) || temporary.getFile().getSize() != from.getSize() ||
      !temporary.overwriteTargetFileWithTemporary())
    return juce::Result::fail("Can't copy " + from.getFullPathName() + " to " +
                              to.getParentDirectory().getFullPathName());
  return juce::Result::ok();
}

juce::Result WriteSettings(const Project& project, const juce::File& folder) {
  auto how = juce::Result::ok();
  ForEachPlugin(project, [&](int, const Plugin& plugin) {
    const auto& settings = plugin.settings;
    if (how.failed() || settings.name().isEmpty()) return;
    const auto file = FileOf(settings, folder);
    // Of another size, it was cut short by something else.
    if (file.existsAsFile() && file.getSize() == static_cast<juce::int64>(settings->getSize()))
      return;
    how = file.getParentDirectory().createDirectory();
    if (how.wasOk()) how = Write(settings->getData(), settings->getSize(), file);
  });
  return how;
}

juce::var ToJson(const engine::Curve& curve) {
  juce::Array<juce::var> json;
  for (const auto& point : curve) {
    std::array<char, 32> value{};  // As short as reads back the same.
    std::to_chars(value.data(), value.data() + value.size(), point.value);
    json.add(juce::String(juce::int64{point.at}) + " " + juce::String(value.data()));
  }
  return json;
}

// A list, as an ID may be anything.
juce::var ToJson(const engine::ParameterCurves& curves) {
  juce::Array<juce::var> json;
  for (const auto& [id, points] : curves) {
    auto curve = std::make_unique<juce::DynamicObject>();
    curve->setProperty("parameter", juce::String::fromUTF8(id.c_str()));
    curve->setProperty("points", ToJson(points));
    json.add(curve.release());
  }
  return json;
}

constexpr std::array kTargets{"volume", "pan", "parameter"};  // As engine::Signal::To has them.

juce::var ToJson(const std::vector<engine::Signal>& signals) {
  juce::Array<juce::var> json;
  for (const auto& signal : signals) {
    auto each = std::make_unique<juce::DynamicObject>();
    each->setProperty("from", signal.from);
    each->setProperty("output", signal.channel);
    each->setProperty("to", kTargets[static_cast<size_t>(signal.to)]);
    if (signal.to == engine::Signal::To::kParameter)
      each->setProperty("parameter", juce::String::fromUTF8(signal.parameter.c_str()));
    each->setProperty("depth", signal.depth);
    json.add(each.release());
  }
  return json;
}

juce::var ToJson(const Plugin& plugin) {
  auto json = std::make_unique<juce::DynamicObject>();
  json->setProperty("format", plugin.format);
  json->setProperty("name", plugin.name);
  json->setProperty("manufacturer", plugin.manufacturer);
  json->setProperty("id", juce::String::toHexString(plugin.id));
  json->setProperty("settings", plugin.settings.name());
  json->setProperty("curves", ToJson(plugin.curves));
  json->setProperty("signals", ToJson(plugin.signals));
  return json.release();
}

juce::var ToJson(const MixCurves& curves) {
  auto json = std::make_unique<juce::DynamicObject>();
  json->setProperty("volume", ToJson(curves.volume));
  json->setProperty("pan", ToJson(curves.pan));
  json->setProperty("signals", ToJson(curves.signals));
  return json.release();
}

juce::var ToJson(const Effect& effect) {
  auto json = std::make_unique<juce::DynamicObject>();
  json->setProperty("id", effect.id);
  json->setProperty("on", effect.on);
  json->setProperty("hears", effect.hears);
  json->setProperty("plugin", ToJson(effect.plugin));
  return json.release();
}

juce::var ToJson(const Send& send) {
  auto json = std::make_unique<juce::DynamicObject>();
  json->setProperty("to", send.to);
  json->setProperty("level", send.level);
  json->setProperty("curve", ToJson(send.curve));
  return json.release();
}

juce::var ToJson(const engine::Tempo& tempo) {
  auto json = std::make_unique<juce::DynamicObject>();
  json->setProperty("at", juce::int64{tempo.at});
  json->setProperty("bpm", tempo.bpm);
  return json.release();
}

juce::var ToJson(const engine::Meter& meter) {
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
juce::var ToJson(const Place& place);
juce::var ToJson(const Track& track);
juce::var ToJson(const engine::Mix& mix);
template <typename T>
juce::var ToJson(const std::vector<T>& all) {
  juce::Array<juce::var> json;
  for (const auto& each : all) json.add(ToJson(each));
  return json;
}

juce::var ToJson(const Clip& clip) {
  auto json = std::make_unique<juce::DynamicObject>();
  json->setProperty("id", clip.id);
  json->setProperty("name", clip.name);
  json->setProperty("length", juce::int64{clip.length});
  json->setProperty("notes", ToJson(*clip.notes));
  json->setProperty("controls", ToJson(*clip.controls));
  if (clip.audio) {
    auto audio = std::make_unique<juce::DynamicObject>();
    audio->setProperty("file", clip.audio->file);
    audio->setProperty("seconds", clip.audio->seconds);
    json->setProperty(kAudio, audio.release());
  }
  return json.release();
}

juce::var ToJson(const Place& place) {
  auto json = std::make_unique<juce::DynamicObject>();
  json->setProperty("clip", place.clip);
  json->setProperty("start", juce::int64{place.start});
  json->setProperty("length", juce::int64{place.length});
  json->setProperty("offset", juce::int64{place.offset});
  json->setProperty("from", place.from);
  json->setProperty("repeats", place.repeats);
  json->setProperty("cut", place.cut);
  return json.release();
}

juce::var ToJson(const engine::Mix& mix) {
  auto json = std::make_unique<juce::DynamicObject>();
  json->setProperty("volume", mix.volume);
  json->setProperty("pan", mix.pan);
  json->setProperty("mute", mix.mute);
  return json.release();
}

juce::var ToJson(const Track& track) {
  auto json = std::make_unique<juce::DynamicObject>();
  json->setProperty("id", track.id);
  json->setProperty("name", track.name);
  if (track.instrument) json->setProperty("instrument", ToJson(*track.instrument));
  json->setProperty("mix", ToJson(track.mix));
  json->setProperty("effects", ToJson(track.effects));
  json->setProperty("bus", track.bus);
  json->setProperty(kAudio, track.audio);
  json->setProperty("out", track.out);
  json->setProperty("sends", ToJson(track.sends));
  json->setProperty("curves", ToJson(track.curves));
  json->setProperty("mover", track.mover);
  juce::Array<juce::var> follows;
  for (const int each : track.follows) follows.add(each);
  json->setProperty("follows", follows);
  json->setProperty("clips", ToJson(track.clips));
  json->setProperty("places", ToJson(track.places));
  return json.release();
}

juce::var ToJson(const Project& project) {
  auto json = std::make_unique<juce::DynamicObject>();
  json->setProperty("version", kVersion);
  json->setProperty("tempo", ToJson(project.tempo));
  json->setProperty("meters", ToJson(project.meters));
  if (project.loop) json->setProperty("loop", ToJson(*project.loop));
  json->setProperty("loops", project.loops);
  json->setProperty("tracks", ToJson(project.tracks));
  json->setProperty("effects", ToJson(project.effects));
  json->setProperty("mix", ToJson(project.mix));
  json->setProperty("curves", ToJson(project.curves));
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
  requires(!std::same_as<Int, bool>)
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

bool Read(const juce::var& json, bool& on) {
  on = json;
  return json.isBool();
}

bool Read(const juce::var& json, Effect& effect) {
  return Read(json["id"], effect.id) && Read(json["on"], effect.on) &&
         Read(json["plugin"], effect.plugin);
}

bool Read(const juce::var& json, Send& send) {
  return Read(json["to"], send.to) && Read(json["level"], send.level);
}

bool Read(const juce::var& json, engine::Tempo& tempo) {
  return Read(json["at"], tempo.at) && Read(json["bpm"], tempo.bpm);
}

bool Read(const juce::var& json, engine::Meter& meter) {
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

bool Read(const juce::var& json, engine::Point& point) {
  const auto words = juce::StringArray::fromTokens(json.toString(), " ", "");
  if (!json.isString() || words.size() != 2 || !Read(words[0], point.at)) return false;
  auto end = words[1].getCharPointer();
  point.value = static_cast<float>(juce::CharacterFunctions::readDoubleValue(end));
  // All of it, and nothing that JUCE has names for, as infinity.
  return end.isEmpty() && words[1].containsOnly("0123456789.+-e") &&
         juce::CharacterFunctions::isDigit(words[1].getLastCharacter());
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
bool Read(const juce::var& json, Place& place);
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
  return Read(json["id"], clip.id) && Read(json["name"], clip.name) &&
         Read(json["length"], clip.length) && Read(json["notes"], clip.notes) &&
         Read(json["controls"], clip.controls);
}

bool Read(const juce::var& json, Place& place) {
  return Read(json["clip"], place.clip) && Read(json["start"], place.start) &&
         Read(json["length"], place.length) && Read(json["offset"], place.offset);
}

bool Read(const juce::var& json, engine::Mix& mix) {
  return Read(json["volume"], mix.volume) && Read(json["pan"], mix.pan) &&
         Read(json["mute"], mix.mute);
}

bool Read(const juce::var& json, Track& track) {
  return Read(json["name"], track.name) &&
         (!json.hasProperty("instrument") || Read(json["instrument"], track.instrument.emplace()));
}

bool Read(const juce::var& json, engine::ParameterCurves& curves) {
  const auto* const entries = json.getArray();
  if (entries == nullptr) return false;
  for (const auto& entry : *entries) {
    juce::String id;
    engine::Curve curve;
    if (!Read(entry["parameter"], id) || !Read(entry["points"], curve) ||
        !curves.emplace(id.toStdString(), std::move(curve)).second)
      return false;
  }
  return true;
}

bool Read(const juce::var& json, MixCurves& curves) {
  return Read(json["volume"], curves.volume) && Read(json["pan"], curves.pan);
}

bool Read(const juce::var& json, std::vector<engine::Signal>& signals) {
  const auto* const entries = json.getArray();
  if (entries == nullptr) return false;
  for (const auto& entry : *entries) {
    auto& signal = signals.emplace_back();
    juce::String to, parameter;
    double depth = 0.0;
    if (!Read(entry["from"], signal.from) || !Read(entry["output"], signal.channel) ||
        !Read(entry["to"], to) || !Read(entry["depth"], depth))
      return false;
    const auto target =
        std::ranges::find_if(kTargets, [&](const char* name) { return to == name; });
    if (target == kTargets.end()) return false;
    signal.to = static_cast<engine::Signal::To>(target - kTargets.begin());
    if (signal.to == engine::Signal::To::kParameter && !Read(entry["parameter"], parameter))
      return false;
    signal.parameter = parameter.toStdString();
    signal.depth = static_cast<float>(depth);
  }
  return true;
}

bool Read(const juce::var& json, std::vector<int>& ids) {
  const auto* const entries = json.getArray();
  return entries != nullptr && std::ranges::all_of(*entries, [&](const auto& entry) {
           return Read(entry, ids.emplace_back());
         });
}

// What later versions added to each.
bool ReadRest(const juce::var& json, int version, std::vector<Send>& sends) {
  for (size_t i = 0; i < sends.size(); ++i)
    if (version > 7 && !Read(json[static_cast<int>(i)]["curve"], sends[i].curve)) return false;
  return true;
}

bool ReadRest(const juce::var& json, int version, std::vector<Effect>& effects) {
  for (size_t i = 0; i < effects.size(); ++i) {
    const auto& entry = json[static_cast<int>(i)];
    if ((version > 4 && !Read(entry["hears"], effects[i].hears)) ||
        (version > 5 && !Read(entry["plugin"]["curves"], effects[i].plugin.curves)) ||
        (version > 6 && !Read(entry["plugin"]["signals"], effects[i].plugin.signals)))
      return false;
  }
  return true;
}

bool ReadAudio(const juce::var& json, Track& track) {
  for (size_t i = 0; i < track.clips.size(); ++i) {
    const auto& entry = json["clips"][static_cast<int>(i)];
    if (!entry.hasProperty(kAudio)) continue;
    auto& audio = track.clips[i].audio.emplace();
    if (!Read(entry[kAudio]["file"], audio.file) || !Read(entry[kAudio]["seconds"], audio.seconds))
      return false;
  }
  for (size_t i = 0; i < track.places.size(); ++i) {
    const auto& entry = json["places"][static_cast<int>(i)];
    auto& place = track.places[i];
    if (!Read(entry["from"], place.from) || !Read(entry["repeats"], place.repeats) ||
        !Read(entry["cut"], place.cut))
      return false;
  }
  return Read(json[kAudio], track.audio);
}

bool Read(const juce::var& json, int version, Project& project) {
  if (!Read(json["tracks"], project.tracks)) return false;
  for (size_t i = 0; i < project.tracks.size(); ++i) {
    auto& track = project.tracks[i];
    const auto& entry = json["tracks"][static_cast<int>(i)];
    if (version == 1)
      track.id = static_cast<int>(i) + 1;
    else if (!Read(entry["id"], track.id) || !Read(entry["clips"], track.clips) ||
             !Read(entry["places"], track.places) ||
             (version > 2 && !Read(entry["mix"], track.mix)) ||
             (version > 3 && !Read(entry["effects"], track.effects)) ||
             (version > 4 && (!Read(entry["bus"], track.bus) || !Read(entry["out"], track.out) ||
                              !Read(entry["sends"], track.sends))) ||
             (version > 5 && (!Read(entry["curves"], track.curves) ||
                              (track.instrument &&
                               !Read(entry["instrument"]["curves"], track.instrument->curves)))) ||
             (version > 6 &&
              (!Read(entry["curves"]["signals"], track.curves.signals) ||
               !Read(entry["mover"], track.mover) || !Read(entry["follows"], track.follows) ||
               (track.instrument &&
                !Read(entry["instrument"]["signals"], track.instrument->signals)))) ||
             (version > 8 && !ReadAudio(entry, track)) ||
             !ReadRest(entry["sends"], version, track.sends) ||
             !ReadRest(entry["effects"], version, track.effects))
      return false;
  }
  if (version == 1) return true;
  if (version > 3 && !Read(json["effects"], project.effects)) return false;
  if (!ReadRest(json["effects"], version, project.effects)) return false;
  if (version > 7 && (!Read(json["mix"], project.mix) || !Read(json["curves"], project.curves) ||
                      !Read(json["curves"]["signals"], project.curves.signals)))
    return false;
  bool named = true;
  ForEachPlugin(project, [&](int, const Plugin& plugin) {
    named &= plugin.settings.name().isEmpty() || IsName(plugin.settings.name());
  });
  return named && Read(json["tempo"], project.tempo) && Read(json["meters"], project.meters) &&
         (!json.hasProperty("loop") || Read(json["loop"], project.loop.emplace())) &&
         Read(json["loops"], project.loops);
}

bool Valid(engine::Tick at) { return at >= 0 && at <= kLongest; }

bool Valid(const engine::Tempo& tempo) {
  return Valid(tempo.at) && tempo.bpm >= engine::TempoMap::kSlowest &&
         tempo.bpm <= engine::TempoMap::kFastest;
}

bool Valid(const engine::Meter& meter) {
  return Valid(meter.at) && meter.beats >= 1 && meter.beats <= 64 && meter.unit >= 1 &&
         meter.unit <= 64 && juce::isPowerOfTwo(meter.unit);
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

// A song never names a file that isn't its own.
bool Valid(const Audio& audio) {
  return audio.seconds > 0 && audio.seconds <= engine::kLongestRecording &&
         !audio.file.containsOnly(".") && !audio.file.startsWithChar('~') &&
         audio.file == juce::File::createLegalFileName(audio.file);
}

bool Valid(const Clip& clip) {
  const auto valid = [](const auto& each) { return Valid(each); };
  return clip.id >= 1 && clip.id <= kHighestId && Valid(clip.length) &&
         clip.length >= kShortestClip && std::ranges::all_of(*clip.notes, valid) &&
         std::ranges::all_of(*clip.controls, valid) &&
         (!clip.audio || (Valid(*clip.audio) && clip.notes->empty() && clip.controls->empty()));
}

bool ValidVolume(double decibels) {
  return decibels >= engine::Mix::kQuietest && decibels <= engine::Mix::kLoudest;
}

bool Valid(const engine::Mix& mix) {
  return ValidVolume(mix.volume) && mix.pan >= -1.0 && mix.pan <= 1.0;
}

bool Valid(const engine::Curve& curve, float least, float most) {
  return std::ranges::is_sorted(curve, {}, &engine::Point::at) &&
         std::ranges::all_of(curve, [&](const auto& point) {
           return Valid(point.at) && point.value >= least && point.value <= most;
         });
}

bool Valid(const engine::ParameterCurves& curves) {
  return std::ranges::all_of(
      curves, [](const auto& each) { return !each.second.empty() && Valid(each.second, 0, 1); });
}

bool ValidVolume(const engine::Curve& curve) {
  return Valid(curve, engine::Mix::kQuietest, engine::Mix::kLoudest);
}

// Apart from where they are from. `curves` are those of the plug-in that has them, or none.
bool Valid(const std::vector<engine::Signal>& signals, const engine::ParameterCurves* curves) {
  for (auto each = signals.begin(); each != signals.end(); ++each) {
    const bool to_parameter = each->to == engine::Signal::To::kParameter;
    if (to_parameter != (curves != nullptr) || (to_parameter && !curves->contains(each->parameter)))
      return false;
    if (each->channel < 0 || !(std::abs(each->depth) <= 1.0f) || each->depth == 0.0f ||
        std::any_of(
            signals.begin(), each, [&](const auto& other) { return SameWay(*each, other); }))
      return false;
  }
  return true;
}

bool Valid(const MixCurves& curves) {
  return ValidVolume(curves.volume) && Valid(curves.pan, -1, 1) && Valid(curves.signals, nullptr);
}

bool Valid(const Plugin& plugin) {
  return Valid(plugin.curves) && Valid(plugin.signals, &plugin.curves);
}

bool Valid(const Track& track) {
  if (!Valid(track.curves) || (track.instrument && !Valid(*track.instrument))) return false;
  if (track.mover ? track.bus || track.out != 0 || !track.sends.empty() : !track.follows.empty())
    return false;
  if (track.bus && (track.instrument || !track.clips.empty())) return false;
  if (track.audio && (track.instrument || track.bus || track.mover)) return false;
  std::map<int, const Clip*> clips;
  for (const auto& clip : track.clips)
    if (!Valid(clip) || clip.audio.has_value() != track.audio ||
        !clips.emplace(clip.id, &clip).second)
      return false;
  return Valid(track.mix) && std::ranges::all_of(track.places, [&](const Place& place) {
           const auto clip = clips.find(place.clip);
           return clip != clips.end() && Valid(place.start) && Valid(place.length) &&
                  place.length > 0 && Valid(place.start + place.length) && place.offset >= 0 &&
                  (track.audio ? place.offset == 0 && place.from >= 0 &&
                                     place.from < clip->second->audio->seconds
                               : place.offset < clip->second->length && place.from == 0 &&
                                     !place.repeats && !place.cut);
         });
}

// The notes that a clip plays, in order, over and over.
class Turns {
 public:
  explicit Turns(const Clip& clip) : length_(clip.length) {
    std::ranges::copy_if(*clip.notes, std::back_inserter(notes_),
                         [&](const auto& note) { return note.start < length_; });
    if (!std::ranges::is_sorted(notes_, {}, &engine::Note::start))
      std::ranges::stable_sort(notes_, {}, &engine::Note::start);
  }

  // How many begin before `at`, from the beginning of the first turn.
  juce::int64 Before(engine::Tick at) const {
    const auto rest = std::ranges::lower_bound(notes_, at % length_, {}, &engine::Note::start);
    return at / length_ * std::ssize(notes_) + (rest - notes_.begin());
  }

  // The one that has `index` before it.
  engine::Note At(juce::int64 index) const {
    const auto turn = index / std::ssize(notes_) * length_;
    auto note = notes_[static_cast<size_t>(index % std::ssize(notes_))];
    note.length = std::min(note.length, length_ - note.start);
    note.start += turn;
    return note;
  }

 private:
  engine::Tick length_;
  std::vector<engine::Note> notes_;
};

// Calls `with` with each place of a valid track, the turns of its clip, and the first of their
// notes that it plays and the one after the last.
template <typename With>
void ForEachPlace(const Track& track, With with) {
  std::map<int, const Clip*> clips;
  for (const auto& clip : track.clips) clips.emplace(clip.id, &clip);
  std::map<int, Turns> all;
  for (const auto& place : track.places) {
    const auto& turns = all.try_emplace(place.clip, *clips.at(place.clip)).first->second;
    with(place, turns, turns.Before(place.offset), turns.Before(place.offset + place.length));
  }
}

// How many notes a valid track plays.
juce::int64 CountNotes(const Track& track) {
  juce::int64 notes = 0;
  ForEachPlace(track, [&](const Place&, const Turns&, juce::int64 first, juce::int64 end) {
    notes += end - first;
  });
  return notes;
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
  auto how = juce::Result::ok();
  ForEachPlugin(project, [&](int, Plugin& plugin) {
    auto& settings = plugin.settings;
    if (how.failed() || settings.name().isEmpty()) return;
    const auto file = FileOf(settings, folder);
    juce::MemoryBlock bytes;
    if (file.loadFileAsData(bytes))
      settings = {std::move(bytes), settings.name()};
    else
      how = juce::Result::fail("Can't read " + file.getFullPathName());
  });
  return how;
}

juce::Result Load(const juce::File& file, Project& project) {
  const auto folder = file.getParentDirectory();
  if (!file.existsAsFile())
    return juce::Result::fail("No song found in " + folder.getFullPathName());
  const auto json = juce::JSON::parse(file);
  const int version = json["version"].isInt() ? static_cast<int>(json["version"]) : 0;
  if (version > kVersion)
    return juce::Result::fail("This song was saved by a newer version of MuchQ Studio");
  Project read;
  if (version < 1 || !Read(json, version, read) || (version == 1 && !ReadFirstSettings(read)))
    return juce::Result::fail(file.getFullPathName() + " is damaged");
  if (const auto checked = Check(read); checked.failed()) return checked;
  if (version > 1)
    if (const auto all = ReadSettings(read, folder); all.failed()) return all;
  project = std::move(read);
  return juce::Result::ok();
}

// Every name of settings in the text of a project, each of which is a string of its own there.
void FindNames(const juce::MemoryBlock& text, std::set<juce::String>& names) {
  constexpr size_t kLength = 32;
  const auto* const start = static_cast<const char*>(text.getData());
  const std::string_view all(start, text.getSize());
  for (auto at = all.find('"'); at != std::string_view::npos; at = all.find('"', at + 1)) {
    if (at + kLength + 1 >= all.size() || all[at + kLength + 1] != '"') continue;
    const juce::String name(start + at + 1, kLength);
    if (IsName(name)) names.insert(name);
  }
}

// Deletes the settings that none of the projects in `folder` needs, those set aside among them, and
// what a save left that was cut short. If it can't tell, it deletes nothing.
void DropSettings(const juce::File& folder) {
  const auto files = SettingsOf(folder).findChildFiles(juce::File::findFiles, false, "*.bin");
  if (files.isEmpty()) return;
  std::set<juce::String> needed;
  bool looked = false;
  for (const auto& file : folder.findChildFiles(juce::File::findFilesAndDirectories, false)) {
    looked = looked || file == SettingsOf(folder);
    if (!file.existsAsFile() || !file.hasFileExtension(".json")) continue;
    if (file.getFileName().startsWith("autosave_temp")) {
      file.deleteFile();
      continue;
    }
    juce::MemoryBlock text;
    if (!file.loadFileAsData(text) || text.isEmpty()) return;
    FindNames(text, needed);
  }
  if (!looked) return;
  for (const auto& file : files) {
    const auto name = file.getFileNameWithoutExtension();
    if (IsName(name.upToFirstOccurrenceOf("_temp", false, false)) && !needed.contains(name))
      file.deleteFile();
  }
}

juce::Result WriteUnsaved(const Project& project, const juce::File& folder) {
  if (const auto made = folder.createDirectory(); made.failed()) return made;
  // First, so that there is never a project without them.
  if (const auto written = WriteSettings(project, folder); written.failed()) return written;
  const auto text = juce::JSON::toString(ToJson(project)) + "\n";
  return Write(text.toRawUTF8(), text.getNumBytesAsUTF8(), Unsaved(folder));
}

template <typename With>
void ForEachSignal(const std::vector<Effect>& effects, With with) {
  for (const auto& effect : effects)
    for (const auto& signal : effect.plugin.signals) with(signal);
}
// Those that move a track, its instrument or its effects.
template <typename With>
void ForEachSignal(const Track& track, With with) {
  for (const auto& signal : track.curves.signals) with(signal);
  if (track.instrument)
    for (const auto& signal : track.instrument->signals) with(signal);
  ForEachSignal(track.effects, with);
}

// What has the sound of each track: the buses that it goes to, and with `ears` the tracks with an
// effect whose sidechain hears it, and those that it moves.
std::map<int, std::set<int>> Routes(const Project& project, bool ears = true) {
  std::map<int, std::set<int>> to;
  for (const auto& track : project.tracks) {
    if (track.out != 0) to[track.id].insert(track.out);
    for (const auto& send : track.sends) to[track.id].insert(send.to);
    for (const auto& effect : track.effects)
      if (ears && effect.hears != 0) to[effect.hears].insert(track.id);
    if (ears) ForEachSignal(track, [&](const auto& signal) { to[signal.from].insert(track.id); });
  }
  return to;
}

// Whether each goes to buses that are there, once each, and nothing hears itself.
bool RoutesAreValid(const Project& project) {
  const auto there = [&](const std::vector<Effect>& effects) {
    return std::ranges::all_of(effects, [&](const auto& effect) {
      return effect.hears == 0 || Find(project, effect.hears) != nullptr;
    });
  };
  if (!there(project.effects)) return false;
  bool moved = true;
  const auto is_mover = [&](const engine::Signal& signal) {
    const auto* const from = Find(project, signal.from);
    moved = moved && from != nullptr && from->mover;
  };
  ForEachSignal(project.effects, is_mover);
  for (const auto& signal : project.curves.signals) is_mover(signal);
  for (const auto& track : project.tracks) ForEachSignal(track, is_mover);
  if (!moved) return false;
  for (const auto& track : project.tracks) {
    std::set<int> followed;
    for (const int each : track.follows)
      if (each == track.id || !Find(project, each) || !followed.insert(each).second) return false;
    std::set<int> targets;
    const auto goes = [&](int to) {
      const auto* const bus = Find(project, to);
      return bus != nullptr && bus->bus && targets.insert(to).second;
    };
    if (!there(track.effects) || (track.out != 0 && !goes(track.out))) return false;
    for (const auto& send : track.sends)
      if (!goes(send.to) || !ValidVolume(send.level) || !ValidVolume(send.curve)) return false;
  }
  // Takes those that nothing which is left goes to, until none is.
  auto to = Routes(project);
  std::map<int, int> sources;
  for (const auto& [from, targets] : to)
    for (const int target : targets) ++sources[target];
  std::vector<int> next;
  for (const auto& track : project.tracks)
    if (!sources.contains(track.id)) next.push_back(track.id);
  size_t taken = 0;
  for (; taken < next.size(); ++taken) {
    const int from = next[taken];
    for (const int target : to[from])
      if (--sources[target] == 0) next.push_back(target);
  }
  return taken == project.tracks.size();
}

// Returns whether it takes away the only one of `signals` that moves its parameter.
bool Put(std::vector<engine::Signal>& signals, const engine::Signal& signal) {
  const auto there =
      std::ranges::find_if(signals, [&](const auto& each) { return SameWay(each, signal); });
  if (signal.depth != 0.0f) {
    if (there == signals.end())
      signals.push_back(signal);
    else
      *there = signal;
    return false;
  }
  if (there == signals.end()) return false;
  signals.erase(there);
  return std::ranges::count(signals, signal.parameter, &engine::Signal::parameter) == 0;
}

// A curve of one point at the start is only where a knob would be. One that is elsewhere was drawn.
void Free(Plugin& plugin, const std::string& parameter) {
  if (const auto curve = plugin.curves.find(parameter);
      curve != plugin.curves.end() && curve->second.size() == 1 && curve->second[0].at == 0)
    plugin.curves.erase(curve);
}

// Takes back all that `mover` moves.
void LetGo(Project& project, int mover) {
  const auto from = [&](const engine::Signal& signal) { return signal.from == mover; };
  std::erase_if(project.curves.signals, from);
  for (auto& track : project.tracks) std::erase_if(track.curves.signals, from);
  ForEachPlugin(project, [&](int, Plugin& plugin) {
    for (const auto& signal : std::vector(plugin.signals))
      if (from(signal)) {
        auto none = signal;
        none.depth = 0.0f;
        SetSignal(plugin, none);
      }
  });
}

// The first tick that isn't before `seconds`, whatever was lost in the sums.
engine::Tick TickFrom(const engine::TempoMap& tempo, double seconds) {
  constexpr double kLost = 1e-6;
  return static_cast<engine::Tick>(std::ceil(tempo.TickAt(seconds) - kLost));
}

// Of this much audio, in whole ticks.
engine::Tick LengthOf(double seconds, engine::Tick start, const engine::TempoMap& tempo) {
  const auto end = TickFrom(tempo, tempo.SecondsAt(static_cast<double>(start)) + seconds);
  return std::max<engine::Tick>(1, end - start);
}

}  // namespace

juce::Result Check(const Project& project) {
  const auto valid = [](const auto& each) { return Valid(each); };
  const auto damaged = juce::Result::fail("This song is damaged");
  std::set<int> ids;
  const auto fresh = [&](const auto& each) {
    return each.id >= 1 && each.id <= kHighestId && ids.insert(each.id).second;
  };
  const auto fine = [&](const Effect& effect) { return fresh(effect) && Valid(effect.plugin); };
  juce::int64 notes = 0;
  if (!std::ranges::all_of(project.effects, fine) || !Valid(project.mix) || project.mix.mute ||
      !Valid(project.curves))
    return damaged;
  for (const auto& track : project.tracks) {
    if (!Valid(track) || !fresh(track) || !std::ranges::all_of(track.effects, fine)) return damaged;
    notes += CountNotes(track);
    for (const int each : track.follows)
      if (const auto* const other = Find(project, each); other && Valid(*other))
        notes += CountNotes(*other);
  }
  const auto& loop = project.loop;
  if (!RoutesAreValid(project) || !std::ranges::all_of(project.tempo, valid) ||
      !std::ranges::all_of(project.meters, valid) ||
      (loop && (!Valid(loop->start) || !Valid(loop->end) ||
                loop->end - loop->start < engine::kShortestLoop)))
    return damaged;
  if (notes > kMostNotes)
    return juce::Result::fail("Too many notes (limit " + juce::String(kMostNotes) + ")");
  return juce::Result::ok();
}

const Track* Find(const Project& project, int track) {
  const auto found = std::ranges::find(project.tracks, track, &Track::id);
  return found == project.tracks.end() ? nullptr : &*found;
}

Track* Find(Project& project, int track) {
  return const_cast<Track*>(Find(std::as_const(project), track));
}

void Remove(Project& project, int gone) {
  const auto deafen = [&](std::vector<Effect>& effects) {
    for (auto& effect : effects)
      if (effect.hears == gone) effect.hears = 0;
  };
  LetGo(project, gone);
  std::erase_if(project.tracks, [&](const auto& track) { return track.id == gone; });
  deafen(project.effects);
  for (auto& track : project.tracks) {
    deafen(track.effects);
    if (track.out == gone) track.out = 0;
    std::erase(track.follows, gone);
    std::erase_if(track.sends, [&](const auto& send) { return send.to == gone; });
  }
}

std::set<int> ReachedFrom(const Project& project, std::set<int> from, bool ears) {
  const auto routes = Routes(project, ears);
  std::vector<int> next(from.begin(), from.end());
  while (!next.empty()) {
    const auto found = routes.find(next.back());
    next.pop_back();
    if (found == routes.end()) continue;
    for (const int each : found->second)
      if (from.insert(each).second) next.push_back(each);
  }
  return from;
}

bool IsHeard(const Project& project, int track, const std::function<bool(int, int)>& passes) {
  std::set<int> seen{track};
  std::vector<int> next{track};
  while (!next.empty()) {
    const auto* const from = Find(project, next.back());
    next.pop_back();
    if (from == nullptr || from->mix.mute || from->mover) continue;
    if (from->out == 0 && passes(from->id, 0)) return true;
    const auto go = [&](int to) {
      if (to != 0 && passes(from->id, to) && seen.insert(to).second) next.push_back(to);
    };
    go(from->out);
    for (const auto& send : from->sends) go(send.to);
  }
  return false;
}

const std::vector<Effect>* EffectsOf(const Project& project, int track) {
  if (track == engine::kMix) return &project.effects;
  const auto* const found = Find(project, track);
  return found == nullptr ? nullptr : &found->effects;
}

std::vector<Effect>* EffectsOf(Project& project, int track) {
  return const_cast<std::vector<Effect>*>(EffectsOf(std::as_const(project), track));
}

const engine::Mix* MixOf(const Project& project, int track) {
  if (track == engine::kMix) return &project.mix;
  const auto* const found = Find(project, track);
  return found == nullptr ? nullptr : &found->mix;
}

engine::Mix* MixOf(Project& project, int track) {
  return const_cast<engine::Mix*>(MixOf(std::as_const(project), track));
}

const MixCurves* MixCurvesOf(const Project& project, int track) {
  if (track == engine::kMix) return &project.curves;
  const auto* const found = Find(project, track);
  return found == nullptr ? nullptr : &found->curves;
}

MixCurves* MixCurvesOf(Project& project, int track) {
  return const_cast<MixCurves*>(MixCurvesOf(std::as_const(project), track));
}

const Send* SendOf(const Project& project, int track, int to) {
  const auto* const from = Find(project, track);
  if (from == nullptr) return nullptr;
  const auto send = std::ranges::find(from->sends, to, &Send::to);
  return send == from->sends.end() ? nullptr : &*send;
}

Send* SendOf(Project& project, int track, int to) {
  return const_cast<Send*>(SendOf(std::as_const(project), track, to));
}

const Plugin* PluginOf(const Project& project, int id) {
  const Plugin* found = nullptr;
  ForEachPlugin(project, [&](int each, const Plugin& plugin) {
    if (each == id) found = &plugin;
  });
  return found;
}

Plugin* PluginOf(Project& project, int id) {
  return const_cast<Plugin*>(PluginOf(std::as_const(project), id));
}

engine::Curves CurvesOf(const MixCurves& curves) {
  return {.volume = curves.volume, .pan = curves.pan, .signals = curves.signals};
}

engine::Curves CurvesOf(const Track& track) {
  auto all = CurvesOf(track.curves);
  if (!track.instrument) return all;
  all.parameters = track.instrument->curves;
  std::ranges::copy(track.instrument->signals, std::back_inserter(all.signals));
  return all;
}

engine::Curves CurvesOf(const Plugin& plugin) {
  return {.parameters = plugin.curves, .signals = plugin.signals};
}

void SetSignal(MixCurves& curves, const engine::Signal& signal) { Put(curves.signals, signal); }

void SetSignal(Plugin& plugin, const engine::Signal& signal) {
  if (Put(plugin.signals, signal)) Free(plugin, signal.parameter);
}

void SetMover(Project& project, int id, bool mover) {
  auto* const track = Find(project, id);
  if (track == nullptr || track->bus) return;
  LetGo(project, id);
  track->mover = mover;
  track->follows.clear();
  if (!mover) return;
  track->out = 0;
  track->sends.clear();
  track->mix.mute = false;
  track->curves.signals.clear();
}

std::vector<engine::Note> NotesOf(const Track& track) {
  std::vector<engine::Note> all;
  ForEachPlace(track,
               [&](const Place& place, const Turns& turns, juce::int64 first, juce::int64 end) {
                 for (auto index = first; index < end; ++index) {
                   auto note = turns.At(index);
                   note.length = std::min(note.length, place.offset + place.length - note.start);
                   note.start += place.start - place.offset;
                   all.push_back(note);
                 }
               });
  return all;
}

std::vector<engine::Note> NotesOf(const Project& project, const Track& track) {
  if (track.follows.empty()) return NotesOf(track);
  const auto by_key = [](const engine::Note& note) { return std::tuple(note.key, note.start); };
  std::vector<engine::Note> all;
  const auto add = [&](const Track& its) {
    auto notes = NotesOf(its);
    std::ranges::stable_sort(notes, {}, by_key);
    // A track has one note for each key, which the next ends.
    for (size_t i = 1; i < notes.size(); ++i)
      if (auto& last = notes[i - 1]; last.key == notes[i].key)
        last.length = std::min(last.length, notes[i].start - last.start);
    std::ranges::copy(notes, std::back_inserter(all));
  };
  add(track);
  for (const int id : track.follows)
    if (const auto* const other = Find(project, id)) add(*other);
  // Together they hold it until the last ends.
  std::ranges::stable_sort(all, {}, by_key);
  for (size_t i = 1; i < all.size(); ++i) {
    auto &last = all[i - 1], &next = all[i];
    if (last.key != next.key || last.start + last.length <= next.start) continue;
    next.length = std::max(next.length, last.start + last.length - next.start);
    last.length = next.start - last.start;
  }
  return all;
}

std::vector<engine::Sound> SoundsOf(const Track& track, const juce::File& folder) {
  std::vector<engine::Sound> all;
  for (const auto& place : track.places)
    if (const auto clip = std::ranges::find(track.clips, place.clip, &Clip::id);
        clip != track.clips.end() && clip->audio)
      all.push_back({SoundFile(folder, clip->audio->file), place.start, place.length, place.from,
                     place.repeats});
  return all;
}

engine::Tick LengthOf(const Audio& audio, engine::Tick start, const engine::TempoMap& tempo) {
  return LengthOf(audio.seconds, start, tempo);
}

engine::Tick EarliestOf(const Clip& clip, const Place& place, const engine::TempoMap& tempo) {
  if (!clip.audio || place.repeats) return 0;
  const double begins = tempo.SecondsAt(static_cast<double>(place.start)) - place.from;
  return begins <= 0 ? 0 : std::min(place.start, TickFrom(tempo, begins));
}

Place From(const Clip& clip, Place place, engine::Tick at, const engine::TempoMap& tempo) {
  const auto end = place.start + place.length;
  if (clip.audio) {
    const double whole = clip.audio->seconds;
    const double from = place.from + tempo.SecondsAt(static_cast<double>(at)) -
                        tempo.SecondsAt(static_cast<double>(place.start));
    // So near to where it goes round, or to its end, that the file couldn't tell.
    const double last = std::max(whole - kInstant, 0.0);
    if (place.repeats) {
      place.from = std::fmod(std::fmod(from, whole) + whole, whole);
      if (place.from >= last || place.from <= kInstant) place.from = 0.0;
    } else {
      place.from = std::clamp(from, 0.0, last);
    }
  } else {
    place.offset = ((place.offset + at - place.start) % clip.length + clip.length) % clip.length;
  }
  place.start = at;
  place.length = end - at;
  return place.repeats ? Until(clip, place, end, tempo) : place;
}

Place Until(const Clip& clip, Place place, engine::Tick end, const engine::TempoMap& tempo) {
  const auto was = std::exchange(place.length, end - place.start);
  if (!clip.audio) return place;
  const auto whole = LengthOf(clip.audio->seconds - place.from, place.start, tempo);
  // One that is longer already is silent there.
  place.repeats = place.length > (place.repeats ? whole : std::max(whole, was));
  place.cut = !place.repeats && std::abs(place.length - whole) > 1;  // That much is rounding.
  return place;
}

void KeepPace(Project& project) {
  const engine::TempoMap tempo(project.tempo);
  for (auto& track : project.tracks)
    for (auto& place : track.places) {
      const auto clip = std::ranges::find(track.clips, place.clip, &Clip::id);
      if (clip == track.clips.end() || !clip->audio || place.repeats || place.cut) continue;
      place.length = std::min(LengthOf(clip->audio->seconds - place.from, place.start, tempo),
                              kLongest - place.start);
    }
}

juce::File SoundFile(const juce::File& folder, const juce::String& name) {
  return folder.getChildFile(kAudio).getChildFile(name);
}

juce::String NewSoundName(const juce::String& from) {
  const auto legal = juce::File::createLegalFileName(from);
  const auto type =
      legal.containsChar('.') ? legal.fromLastOccurrenceOf(".", true, false).substring(0, 10) : "";
  const auto stem = legal.upToLastOccurrenceOf(".", false, false).trimCharactersAtStart(".~");
  return (stem.isEmpty() ? juce::String("Sound") : stem.substring(0, 80)) + "-" +
         juce::Uuid().toString().substring(0, 8) + type;
}

juce::Result KeepSound(const juce::File& sound, const juce::File& folder, juce::String& name) {
  if (!sound.hasReadAccess()) return juce::Result::fail("Can't read " + sound.getFileName());
  auto file = sound;  // As a Mac would copy a link, and not what it is to. It goes somewhere.
  while (file.isSymbolicLink()) file = file.getLinkedTarget();
  for (const auto& kept :
       SoundFile(folder, "x").getParentDirectory().findChildFiles(juce::File::findFiles, false))
    if (kept.hasIdenticalContentTo(file)) {
      name = kept.getFileName();
      return juce::Result::ok();
    }
  name = NewSoundName(sound.getFileName());
  return Copy(file, SoundFile(folder, name));
}

juce::Result CopySounds(const std::set<juce::String>& names, const juce::File& from,
                        const juce::File& to) {
  if (from == to) return juce::Result::ok();
  for (const auto& name : names) {
    const auto sound = SoundFile(from, name), copy = SoundFile(to, name);
    if (!sound.existsAsFile() || copy.hasIdenticalContentTo(sound)) continue;
    if (const auto how = Copy(sound, copy); how.failed()) return how;
  }
  return juce::Result::ok();
}

void DropSounds(const juce::File& folder) {
  if (folder.getNumberOfChildFiles(juce::File::findFiles, "*.json") == 0)
    folder.getChildFile(kAudio).deleteRecursively();
}

void RemovePlace(Track& track, const Place& place) {
  const auto there = std::ranges::find(track.places, place);
  if (there == track.places.end()) return;
  const int clip = place.clip;
  track.places.erase(there);
  if (std::ranges::count(track.places, clip, &Place::clip) == 0)
    std::erase_if(track.clips, [&](const auto& each) { return each.id == clip; });
}

engine::Tick EndOf(const Project& project) {
  engine::Tick end = 0;
  for (const auto& track : project.tracks)
    for (const auto& place : track.places) end = std::max(end, place.start + place.length);
  return end;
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

juce::File AutosaveOf(const juce::File& folder) { return Unsaved(folder); }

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
