#include "domains/media/libs/audio/presets/presets.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

namespace audio {
namespace {

// Where a session keeps the preset it came from.
constexpr char kNameKey[] = "preset";
constexpr char kFactoryKey[] = "preset_factory";
constexpr char kChangedKey[] = "preset_changed";
constexpr char kFxOpenKey[] = "fx_open";
// And a preset too, what is attached.
constexpr char kAttachedKey[] = "attached";
constexpr char kAttachedDataKey[] = "attached_data";

juce::String Safe(const juce::String& name) {
  // A leading dot would hide the file.
  return juce::File::createLegalFileName(name)
      .trim()
      .trimCharactersAtStart(". ")
      .substring(0, 64)
      .trimEnd();
}

}  // namespace

Presets::Presets(juce::AudioProcessorValueTreeState& state,
                 const std::vector<FactorySound>& factory, const juce::File& folder,
                 Chances chances)
    : state_(state),
      factory_(factory),
      folder_(folder),
      type_(state.state.getType()),
      extension_("." + type_.toString().toLowerCase()),
      chances_(std::move(chances)) {
  if (!Load({kDefault})) SetCurrent({factory_.front().name, true}, Values());
}

juce::File Presets::DefaultFolder(const juce::String& plugin) {
  const auto home = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
#if JUCE_MAC
  return MacFolder(home, plugin);
#else
  return home.getChildFile("MuchQ").getChildFile(plugin).getChildFile("Presets");
#endif
}

juce::File Presets::MacFolder(const juce::File& library, const juce::String& plugin) {
  const auto ours = library.getChildFile("Application Support/MuchQ")
                        .getChildFile(plugin)
                        .getChildFile("Presets");
  const auto usual = library.getChildFile("Audio/Presets/MuchQ").getChildFile(plugin);
  // One that can't be read would look empty.
  if (ours.exists() || !usual.isDirectory() || !usual.hasReadAccess()) return ours;
  // By a name of its own, since another instance may be doing the same, and into place
  // only once it is whole.
  const auto copy = ours.getSiblingFile(juce::Uuid().toString());
  if (!usual.copyDirectoryTo(copy) || !copy.moveFileTo(ours)) copy.deleteRecursively();
  return ours;
}

juce::File Presets::NearestFolder() const {
  auto nearest = folder_;
  while (!nearest.exists() && !nearest.isRoot()) nearest = nearest.getParentDirectory();
  return nearest;
}

std::vector<Preset> Presets::All() const {
  std::vector<Preset> all;
  for (const auto& sound : factory_) all.push_back({sound.name, true});
  auto files = folder_.findChildFiles(juce::File::findFiles, false, "*" + extension_);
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
  const juce::ScopedLock locked(lock_);
  const auto values = Values();
  // A host may hand a value back a rounding away from what it was given.
  return !std::equal(values.begin(), values.end(), loaded_.begin(), loaded_.end(),
                     [](float a, float b) { return std::abs(a - b) < 1e-4f; });
}

bool Presets::Load(const Preset& preset) {
  if (!Open(preset)) return false;
  TellHost();
  return true;
}

bool Presets::Open(const Preset& preset) {
  const juce::ScopedLock locked(lock_);
  if (preset.factory) {
    const auto sound = std::find_if(factory_.begin(), factory_.end(),
                                    [&](const FactorySound& f) { return preset.name == f.name; });
    if (sound == factory_.end()) return false;
    juce::XmlElement xml(type_);
    for (const auto& setting : sound->settings) {
      auto* const parameter = xml.createNewChildElement("PARAM");
      parameter->setAttribute("id", setting.id);
      parameter->setAttribute("value", setting.value);
    }
    KeepAttachmentSettings(xml);
    Replace(std::move(xml));
  } else {
    const auto xml = juce::parseXML(FileOf(preset.name));
    if (xml == nullptr) return false;
    const bool attached = xml->hasAttribute(kAttachedKey);
    if (!attached) KeepAttachmentSettings(*xml);
    if (!Replace(*xml)) return false;
    if (attached) TakeAttachment(*xml);
  }
  SetCurrent(preset, Values());
  before_.clear();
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
  const auto saved = [&] {
    const juce::ScopedLock locked(lock_);
    return current_.factory || current_.name.isEmpty() ? Saved::kNoName : Write(Preset{current_});
  }();
  if (saved == Saved::kYes) TellHost();
  return saved;
}

Presets::Saved Presets::SaveAs(const juce::String& name, bool replace) {
  const Preset preset{Safe(name)};
  if (preset.name.isEmpty()) return Saved::kNoName;
  if (FileOf(preset.name).existsAsFile() && !replace) return Saved::kExists;
  const auto saved = Write(preset);
  if (saved == Saved::kYes) TellHost();
  return saved;
}

Presets::Saved Presets::Write(const Preset& preset) {
  const juce::ScopedLock locked(lock_);
  const auto xml = Whole();
  const auto values = Values();
  if (!folder_.createDirectory() || !xml->writeTo(FileOf(preset.name))) return Saved::kFailed;
  SetCurrent(preset, values);
  return Saved::kYes;
}

Presets::Saved Presets::Rename(const juce::String& name) {
  {
    const juce::ScopedLock locked(lock_);
    const Preset after{Safe(name)};
    if (current_.factory || current_.name.isEmpty()) return Saved::kFailed;
    if (after.name.isEmpty()) return Saved::kNoName;
    const auto from = FileOf(current_.name), to = FileOf(after.name);
    // The same file, on a disk that ignores case, can still change its case.
    if (from != to && to.exists()) return Saved::kExists;
    if (!from.moveFileTo(to)) return Saved::kFailed;
    current_ = after;
  }
  TellHost();
  return Saved::kYes;
}

bool Presets::Delete() {
  {
    const juce::ScopedLock locked(lock_);
    if (current_.factory || current_.name.isEmpty()) return false;
    const auto bin = folder_.getChildFile("Deleted");
    if (!bin.createDirectory() ||
        !FileOf(current_.name).moveFileTo(bin.getNonexistentChildFile(current_.name, extension_)))
      return false;
    SetCurrent({}, Values());
  }
  TellHost();
  return true;
}

void Presets::Randomize(float amount, std::uint32_t seed) {
  {
    const juce::ScopedLock locked(lock_);
    before_ = Values();
  }
  MoveTo(Roll(state_, chances_, amount, seed));
}

void Presets::Undo() {
  MoveTo([&] {
    const juce::ScopedLock locked(lock_);
    return std::exchange(before_, {});
  }());
}

bool Presets::CanUndo() const {
  const juce::ScopedLock locked(lock_);
  return !before_.empty();
}

void Presets::MoveTo(const std::vector<float>& values) {
  for (size_t i = 0; i < values.size(); ++i) {
    auto& parameter = *state_.processor.getParameters()[static_cast<int>(i)];
    if (parameter.getValue() == values[i]) continue;
    parameter.beginChangeGesture();
    parameter.setValueNotifyingHost(values[i]);
    parameter.endChangeGesture();
  }
}

void Presets::Attach(Attachment attachment) {
  {
    const juce::ScopedLock locked(lock_);
    if (attachment == attachment_) return;
    attachment_ = std::move(attachment);
    loaded_.clear();
    attachment_changed_(attachment_);
  }
  TellHost();
}

Attachment Presets::attachment() const {
  const juce::ScopedLock locked(lock_);
  return attachment_;
}

void Presets::OnAttachment(std::function<void(const Attachment&)> changed,
                           std::vector<juce::String> settings, Attachment blank) {
  const juce::ScopedLock locked(lock_);
  attachment_settings_ = std::move(settings);
  blank_ = std::move(blank);
  attachment_changed_ = std::move(changed);
  attachment_changed_(attachment_);
}

std::unique_ptr<juce::XmlElement> Presets::Whole() const {
  auto xml = state_.copyState().createXml();
  const Attachment& kept = attachment_ == Attachment{} ? blank_ : attachment_;
  if (kept == Attachment{}) return xml;
  xml->setAttribute(kAttachedKey, kept.name);
  xml->setAttribute(kAttachedDataKey, kept.data);
  return xml;
}

void Presets::TakeAttachment(const juce::XmlElement& sound) {
  Attachment attachment{sound.getStringAttribute(kAttachedKey),
                        sound.getStringAttribute(kAttachedDataKey)};
  if (attachment == attachment_) return;
  attachment_ = std::move(attachment);
  attachment_changed_(attachment_);
}

void Presets::KeepAttachmentSettings(juce::XmlElement& sound) const {
  if (attachment_ == Attachment{}) return;
  for (const auto& id : attachment_settings_) {
    auto* parameter = sound.getChildByAttribute("id", id);
    if (parameter == nullptr) {
      parameter = sound.createNewChildElement("PARAM");
      parameter->setAttribute("id", id);
    }
    parameter->setAttribute("value", state_.getRawParameterValue(id)->load());
  }
}

std::unique_ptr<juce::XmlElement> Presets::Session() {
  const juce::ScopedLock locked(lock_);
  auto xml = Whole();
  const auto preset = current();
  xml->setAttribute(kNameKey, preset.name);
  xml->setAttribute(kFactoryKey, preset.factory ? 1 : 0);
  xml->setAttribute(kChangedKey, Changed() ? 1 : 0);
  if (fx_open_) xml->setAttribute(kFxOpenKey, 1);
  return xml;
}

bool Presets::Restore(const juce::XmlElement& session) {
  const juce::ScopedLock locked(lock_);
  if (!Replace(session)) return false;
  TakeAttachment(session);
  Preset preset{session.getStringAttribute(kNameKey), session.getBoolAttribute(kFactoryKey)};
  // Only a name in the folder, since saving writes to it.
  if (FileOf(preset.name).getParentDirectory() != folder_) preset = {};
  SetCurrent(preset, session.getBoolAttribute(kChangedKey) ? std::vector<float>{} : Values());
  fx_open_ = session.getBoolAttribute(kFxOpenKey);
  before_.clear();
  return true;
}

void Presets::SetFxOpen(bool open) {
  fx_open_ = open;
  TellHost();
}

std::vector<float> Presets::Values() const {
  std::vector<float> values;
  for (const auto* parameter : state_.processor.getParameters())
    values.push_back(parameter->getValue());
  return values;
}

bool Presets::Replace(juce::XmlElement sound) {
  if (!sound.hasTagName(type_)) return false;
  // Kept here alone, or a sound without one would still have the last.
  for (const char* key : {kAttachedKey, kAttachedDataKey, kFxOpenKey}) sound.removeAttribute(key);
  // One NaN would stick in a filter for good. Without a value, a parameter
  // loads its default.
  for (auto* parameter : sound.getChildIterator())
    if (!std::isfinite(parameter->getDoubleAttribute("value"))) parameter->removeAttribute("value");
  state_.replaceState(juce::ValueTree::fromXml(sound));
  return true;
}

void Presets::SetCurrent(const Preset& preset, std::vector<float> values) {
  current_ = preset;
  loaded_ = std::move(values);
}

void Presets::TellHost() {
  state_.processor.updateHostDisplay(
      juce::AudioProcessorListener::ChangeDetails().withNonParameterStateChanged(true));
}

juce::File Presets::FileOf(const juce::String& name) const {
  return folder_.getChildFile(name + extension_);
}

}  // namespace audio
