#ifndef DOMAINS_MEDIA_LIBS_AUDIO_PRESETS_PRESETS_H
#define DOMAINS_MEDIA_LIBS_AUDIO_PRESETS_PRESETS_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>
#include <vector>

namespace audio {

struct Preset {
  juce::String name;
  bool factory = false;

  bool operator==(const Preset&) const = default;
};

struct Setting {
  const char* id;
  float value;  // In the parameter's own units, or a choice's place in its list.
};

struct FactorySound {
  const char* name;
  std::vector<Setting> settings;  // The rest are at their defaults.
};

// Saved sounds: the ones built in, and the player's own, a file each. Knows
// which was loaded last, and whether the sound has changed since.
//
// Reads and writes files, so never call it on the audio thread. A host may save
// or restore a session on any other.
//
// The type of `state` is the plug-in's name for all of this: in its projects, in
// its files and their extension, and for its folder. So it can never change.
class Presets {
 public:
  // A preset of the player's by this name is what a new instance opens with.
  static constexpr char kDefault[] = "Default";

  enum class Saved { kYes, kNoName, kExists, kFailed };

  // A new instance without a preset of its own opens with the first of `factory`,
  // which should be the defaults.
  Presets(juce::AudioProcessorValueTreeState& state, const std::vector<FactorySound>& factory,
          const juce::File& folder);

  // Where a plug-in of this name keeps the player's.
  static juce::File DefaultFolder(const juce::String& plugin);
  const juce::File& folder() const { return folder_; }

  // The built-in ones, then the player's by name, as the folder is now.
  std::vector<Preset> All() const;

  // Without a name, the sound came from no preset.
  Preset current() const;
  bool Changed() const;

  // A preset that can't be read changes nothing.
  bool Load(const Preset& preset);
  // To the next one along that can be read, round the ends.
  bool Step(int direction);

  // Over the player's own that is loaded, or kNoName without one.
  Saved Save();
  // Drops whatever a file name can't hold.
  Saved SaveAs(const juce::String& name, bool replace = false);
  // These two are for the player's own.
  Saved Rename(const juce::String& name);
  bool Delete();  // Into a folder beside the rest, in case it was a mistake.

  // What a host keeps in its project: the sound, and which preset it was.
  std::unique_ptr<juce::XmlElement> Session();
  bool Restore(const juce::XmlElement& session);

 private:
  std::vector<float> Values() const;
  bool Open(const Preset& preset);
  bool Replace(juce::XmlElement sound);
  void SetCurrent(const Preset& preset, std::vector<float> values);
  Saved Write(const Preset& preset);
  // That there is something new to save in the project.
  void TellHost();
  juce::File FileOf(const juce::String& name) const;

  juce::AudioProcessorValueTreeState& state_;
  const std::vector<FactorySound> factory_;
  const juce::File folder_;
  // Kept because another thread may be replacing `state_.state`.
  const juce::Identifier type_;
  const juce::String extension_;
  // Held for the whole of each operation, so that the sound always goes with what
  // follows. Never held to tell the host, which may be waiting to save.
  juce::CriticalSection lock_;
  Preset current_;
  std::vector<float> loaded_;  // The sound as loaded, or nothing if it isn't known.
};

}  // namespace audio

#endif
