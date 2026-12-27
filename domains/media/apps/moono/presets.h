#ifndef DOMAINS_MEDIA_APPS_MOONO_PRESETS_H
#define DOMAINS_MEDIA_APPS_MOONO_PRESETS_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>
#include <vector>

namespace moono {

struct Preset {
  juce::String name;
  bool factory = false;

  bool operator==(const Preset&) const = default;
};

// Saved sounds: the ones built in, and the player's own, a file each. Knows
// which was loaded last, and whether the sound has changed since.
//
// Reads and writes files, so never call it on the audio thread. A host may save
// or restore a session on any other.
class Presets {
 public:
  static constexpr char kExtension[] = ".moono";
  // A preset of the player's by this name is what a new instance opens with.
  static constexpr char kDefault[] = "Default";

  enum class Saved { kYes, kNoName, kExists, kFailed };

  Presets(juce::AudioProcessorValueTreeState& state, const juce::File& folder);

  static juce::File DefaultFolder();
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
  bool Replace(juce::XmlElement sound);
  Saved Write(const Preset& preset);
  void SetCurrent(const Preset& preset, std::vector<float> values);
  // That there is something new to save in the project.
  void TellHost();
  juce::File FileOf(const juce::String& name) const;

  juce::AudioProcessorValueTreeState& state_;
  const juce::File folder_;
  juce::CriticalSection lock_;  // Of what follows.
  Preset current_;
  std::vector<float> loaded_;  // The sound as loaded, or nothing if it isn't known.
};

}  // namespace moono

#endif
