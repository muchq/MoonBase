#include "domains/media/apps/moono/presets.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <utility>

#include "domains/media/apps/moono/parameters.h"

namespace moono {
namespace {

struct Setting {
  const char* id;
  float value;  // In the parameter's own units, or a choice's place in its list.
};

struct Factory {
  const char* name;
  std::vector<Setting> settings;  // The rest are at their defaults.
};

const std::vector<Factory>& FactorySounds() {
  static const std::vector<Factory> kSounds{
      {"Init", {}},
      {"Acid Bass",
       {{id::kCutoff, 320.0f},
        {id::kResonance, 0.78f},
        {id::kDecay, 0.22f},
        {id::kSustain, 0.0f},
        {id::kRelease, 0.08f},
        {id::kGlide, 0.06f},
        {"envelope_cutoff", 3.0f}}},
      {"Sub Bass",
       {{id::kWave, 2},
        {id::kSubShape, 2},
        {id::kSubLevel, 0.8f},
        {id::kCutoff, 500.0f},
        {id::kResonance, 0.1f},
        {id::kSustain, 0.9f},
        {id::kRelease, 0.12f},
        {"envelope_cutoff", 0.5f}}},
      {"Rubber Bass",
       {{id::kWave, 1},
        {id::kWidth, 0.6f},
        {id::kSubLevel, 0.5f},
        {id::kCutoff, 250.0f},
        {id::kResonance, 0.45f},
        {id::kDecay, 0.35f},
        {id::kSustain, 0.2f},
        {"envelope_cutoff", 2.5f},
        {"lfo_width", 0.0f}}},
      {"Wobble Bass",
       {{id::kSubLevel, 0.6f},
        {id::kCutoff, 350.0f},
        {id::kResonance, 0.5f},
        {id::kSustain, 1.0f},
        {id::kRate, 3.0f},
        {"lfo_cutoff", 2.2f},
        {"envelope_cutoff", 0.0f}}},
      {"Growl Bass",
       {{id::kSubLevel, 0.7f},
        {id::kSubOctave, 1},
        {id::kCutoff, 400.0f},
        {id::kResonance, 0.35f},
        {id::kSustain, 0.8f},
        {id::kShape, 3},
        {id::kRate, 9.0f},
        {"lfo_cutoff", 1.5f}}},
      {"Pulse Lead",
       {{id::kWave, 1},
        {id::kWidth, 0.6f},
        {id::kGlide, 0.05f},
        {id::kCutoff, 4500.0f},
        {id::kResonance, 0.2f},
        {id::kSustain, 0.8f},
        {id::kRate, 5.2f},
        {"lfo_tune", 0.12f},
        {"lfo_width", 0.08f}}},
      {"Gliding Lead",
       {{id::kSubShape, 1},
        {id::kSubLevel, 0.4f},
        {id::kGlide, 0.18f},
        {id::kGlideMode, 1},
        {id::kCutoff, 3000.0f},
        {id::kSustain, 0.8f},
        {id::kRate, 5.0f},
        {"lfo_tune", 0.1f},
        {"envelope_cutoff", 1.0f}}},
      {"Flute",
       {{id::kWave, 2},
        {id::kCutoff, 2600.0f},
        {id::kResonance, 0.1f},
        {id::kAttack, 0.07f},
        {id::kSustain, 0.85f},
        {id::kRelease, 0.18f},
        {id::kRate, 4.8f},
        {"lfo_tune", 0.12f},
        {"lfo_level", 1.0f},
        {"envelope_cutoff", 0.6f}}},
      {"Slow Strings",
       {{id::kWave, 1},
        {id::kWidth, 0.65f},
        {id::kSubLevel, 0.3f},
        {id::kCutoff, 1800.0f},
        {id::kAttack, 0.5f},
        {id::kSustain, 0.9f},
        {id::kRelease, 1.4f},
        {id::kRate, 0.7f},
        {"lfo_width", 0.15f},
        {"envelope_cutoff", 0.5f}}},
      {"Pluck",
       {{id::kCutoff, 500.0f},
        {id::kResonance, 0.3f},
        {id::kAttack, 0.002f},
        {id::kDecay, 0.25f},
        {id::kSustain, 0.0f},
        {id::kRelease, 0.25f},
        {"envelope_cutoff", 4.0f}}},
      {"Droid",
       {{id::kWave, 1},
        {id::kCutoff, 900.0f},
        {id::kResonance, 0.6f},
        {id::kSustain, 0.8f},
        {id::kShape, 4},
        {id::kRate, 7.0f},
        {"lfo_cutoff", 2.5f},
        {"envelope_cutoff", 0.0f}}},
      {"Siren",
       {{id::kWave, 2},
        {id::kCutoff, 6000.0f},
        {id::kSustain, 1.0f},
        {id::kRelease, 0.6f},
        {id::kRate, 0.5f},
        {"lfo_tune", 7.0f},
        {"envelope_cutoff", 0.0f}}},
      {"Moon Kick",
       {{id::kWave, 2},
        {id::kTune, -12.0f},
        {id::kCutoff, 2000.0f},
        {id::kAttack, 0.001f},
        {id::kDecay, 0.15f},
        {id::kSustain, 0.0f},
        {id::kRelease, 0.12f},
        {"envelope_tune", 24.0f},
        {"envelope_cutoff", 1.0f}}},
  };
  return kSounds;
}

// Where a session keeps the preset it came from.
constexpr char kNameKey[] = "preset";
constexpr char kFactoryKey[] = "preset_factory";
constexpr char kChangedKey[] = "preset_changed";

juce::String Safe(const juce::String& name) {
  // A leading dot would hide the file.
  return juce::File::createLegalFileName(name)
      .trim()
      .trimCharactersAtStart(". ")
      .substring(0, 64)
      .trimEnd();
}

}  // namespace

Presets::Presets(juce::AudioProcessorValueTreeState& state, const juce::File& folder)
    : state_(state), folder_(folder) {
  if (!Load({kDefault})) SetCurrent({FactorySounds().front().name, true}, Values());
}

juce::File Presets::DefaultFolder() {
  const auto home = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
#if JUCE_MAC
  return home.getChildFile("Audio/Presets/MuchQ/Moono");
#else
  return home.getChildFile("MuchQ/Moono/Presets");
#endif
}

std::vector<Preset> Presets::All() const {
  std::vector<Preset> all;
  for (const auto& sound : FactorySounds()) all.push_back({sound.name, true});
  auto files = folder_.findChildFiles(juce::File::findFiles, false, juce::String("*") + kExtension);
  std::sort(files.begin(), files.end(), [](const juce::File& a, const juce::File& b) {
    return a.getFileName().compareNatural(b.getFileName()) < 0;
  });
  for (const auto& file : files) all.push_back({file.getFileNameWithoutExtension()});
  return all;
}

Preset Presets::current() const {
  const juce::ScopedLock locked(lock_);
  return current_;
}

bool Presets::Changed() const {
  const auto values = Values();
  const juce::ScopedLock locked(lock_);
  // A host may hand a value back a rounding away from what it was given.
  return !std::equal(values.begin(), values.end(), loaded_.begin(), loaded_.end(),
                     [](float a, float b) { return std::abs(a - b) < 1e-4f; });
}

bool Presets::Load(const Preset& preset) {
  if (preset.factory) {
    const auto& sounds = FactorySounds();
    const auto sound = std::find_if(sounds.begin(), sounds.end(),
                                    [&](const Factory& f) { return preset.name == f.name; });
    if (sound == sounds.end()) return false;
    juce::XmlElement xml(state_.state.getType());
    for (const auto& setting : sound->settings) {
      auto* const parameter = xml.createNewChildElement("PARAM");
      parameter->setAttribute("id", setting.id);
      parameter->setAttribute("value", setting.value);
    }
    Replace(std::move(xml));
  } else {
    const auto xml = juce::parseXML(FileOf(preset.name));
    if (xml == nullptr || !Replace(*xml)) return false;
  }
  SetCurrent(preset, Values());
  TellHost();
  return true;
}

bool Presets::Step(int direction) {
  const auto all = All();
  const auto size = static_cast<int>(all.size());
  const auto found = std::find(all.begin(), all.end(), current());
  // From nowhere, on to the first or back to the last.
  int at = found != all.end() ? static_cast<int>(std::distance(all.begin(), found))
                              : (direction > 0 ? -1 : size);
  for (int tried = 0; tried < size; ++tried) {
    at = (at + direction + size) % size;
    if (Load(all[static_cast<size_t>(at)])) return true;
  }
  return false;
}

Presets::Saved Presets::Save() {
  const auto preset = current();
  return preset.factory || preset.name.isEmpty() ? Saved::kNoName : Write(preset);
}

Presets::Saved Presets::SaveAs(const juce::String& name, bool replace) {
  const Preset preset{Safe(name)};
  if (preset.name.isEmpty()) return Saved::kNoName;
  if (FileOf(preset.name).existsAsFile() && !replace) return Saved::kExists;
  return Write(preset);
}

Presets::Saved Presets::Write(const Preset& preset) {
  const auto xml = state_.copyState().createXml();
  const auto values = Values();
  if (!folder_.createDirectory() || !xml->writeTo(FileOf(preset.name))) return Saved::kFailed;
  SetCurrent(preset, values);
  TellHost();
  return Saved::kYes;
}

Presets::Saved Presets::Rename(const juce::String& name) {
  const auto before = current();
  const Preset after{Safe(name)};
  if (before.factory || before.name.isEmpty()) return Saved::kFailed;
  if (after.name.isEmpty()) return Saved::kNoName;
  const auto from = FileOf(before.name), to = FileOf(after.name);
  // The same file, on a disk that ignores case, can still change its case.
  if (from != to && to.exists()) return Saved::kExists;
  if (!from.moveFileTo(to)) return Saved::kFailed;
  const auto values = [&] {
    const juce::ScopedLock locked(lock_);
    return loaded_;
  }();
  SetCurrent(after, values);
  TellHost();
  return Saved::kYes;
}

bool Presets::Delete() {
  const auto preset = current();
  if (preset.factory || preset.name.isEmpty()) return false;
  const auto bin = folder_.getChildFile("Deleted");
  if (!bin.createDirectory() ||
      !FileOf(preset.name).moveFileTo(bin.getNonexistentChildFile(preset.name, kExtension)))
    return false;
  SetCurrent({}, Values());
  TellHost();
  return true;
}

std::unique_ptr<juce::XmlElement> Presets::Session() {
  auto xml = state_.copyState().createXml();
  const auto preset = current();
  xml->setAttribute(kNameKey, preset.name);
  xml->setAttribute(kFactoryKey, preset.factory ? 1 : 0);
  xml->setAttribute(kChangedKey, Changed() ? 1 : 0);
  return xml;
}

bool Presets::Restore(const juce::XmlElement& session) {
  if (!Replace(session)) return false;
  Preset preset{session.getStringAttribute(kNameKey), session.getBoolAttribute(kFactoryKey)};
  // Only a name in the folder, since saving writes to it.
  if (FileOf(preset.name).getParentDirectory() != folder_) preset = {};
  SetCurrent(preset, session.getBoolAttribute(kChangedKey) ? std::vector<float>{} : Values());
  return true;
}

std::vector<float> Presets::Values() const {
  std::vector<float> values;
  for (const auto* parameter : state_.processor.getParameters())
    values.push_back(parameter->getValue());
  return values;
}

bool Presets::Replace(juce::XmlElement sound) {
  if (!sound.hasTagName(state_.state.getType())) return false;
  // One NaN would stick in the voice for good. Without a value, a parameter
  // loads its default.
  for (auto* parameter : sound.getChildIterator())
    if (!std::isfinite(parameter->getDoubleAttribute("value"))) parameter->removeAttribute("value");
  state_.replaceState(juce::ValueTree::fromXml(sound));
  return true;
}

void Presets::SetCurrent(const Preset& preset, std::vector<float> values) {
  const juce::ScopedLock locked(lock_);
  current_ = preset;
  loaded_ = std::move(values);
}

void Presets::TellHost() {
  state_.processor.updateHostDisplay(
      juce::AudioProcessorListener::ChangeDetails().withNonParameterStateChanged(true));
}

juce::File Presets::FileOf(const juce::String& name) const {
  return folder_.getChildFile(name + kExtension);
}

}  // namespace moono
