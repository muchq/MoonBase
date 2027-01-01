#ifndef DOMAINS_MEDIA_LIBS_AUDIO_PRESETS_PRESETS_H
#define DOMAINS_MEDIA_LIBS_AUDIO_PRESETS_PRESETS_H

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

#include "domains/media/libs/audio/presets/randomize.h"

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

// A file that a sound needs besides its settings, such as a recording.
struct Attachment {
  juce::String name;
  juce::String data;  // Text: base64 for a file, or whatever its owner reads back.

  bool operator==(const Attachment&) const = default;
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
          const juce::File& folder, Chances chances = {});

  // Where a plug-in of this name keeps the player's.
  static juce::File DefaultFolder(const juce::String& plugin);
  // The same on a Mac, given ~/Library. Audio/Presets is the usual place, but some
  // installers leave it writable only by root. Copies what is there for this plug-in
  // the first time, for the players who have saved some.
  static juce::File MacFolder(const juce::File& library, const juce::String& plugin);
  const juce::File& folder() const { return folder_; }
  // That folder, or the nearest above it that exists: where a save that fails was stopped.
  juce::File NearestFolder() const;

  const std::vector<FactorySound>& factory() const { return factory_; }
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

  // Nothing to randomize, unless the plug-in says what chance may do.
  const Chances& chances() const { return chances_; }
  // Moves the sound: see Roll. As if by hand, a gesture for each parameter that moves,
  // so only on the message thread.
  void Randomize(float amount, std::uint32_t seed);
  // What the player last chose. Message thread only.
  float amount() const { return amount_; }
  void SetAmount(float amount) { amount_ = amount; }
  // Whether the editor's effects row is open: kept with the project, but no part of the sound.
  bool fx_open() const { return fx_open_; }
  void SetFxOpen(bool open);
  // Back to before the last Randomize, once, and until another sound is loaded.
  void Undo();
  bool CanUndo() const;

  // Projects and the player's own presets carry it whole, so it can't go missing. The built-in
  // sounds, and presets saved with nothing attached, leave whichever is there: see `blank`.
  void Attach(Attachment attachment);
  Attachment attachment() const;
  // Calls `changed` at once with what is there, and then with every other that replaces it, on
  // whatever thread that is. It must not ask the host for anything. `settings` are the IDs of
  // those that say something of what is attached, not of the sound. So where a sound leaves that
  // alone, it leaves them too.
  // `blank` is what is saved while nothing is attached, for a plug-in whose sound is never
  // without: its presets then always bring theirs.
  void OnAttachment(std::function<void(const Attachment&)> changed,
                    std::vector<juce::String> settings = {}, Attachment blank = {});

  // What a host keeps in its project: the sound, and which preset it was.
  std::unique_ptr<juce::XmlElement> Session();
  bool Restore(const juce::XmlElement& session);

 private:
  std::vector<float> Values() const;
  bool Open(const Preset& preset);
  bool Replace(juce::XmlElement sound);
  // The sound with what is attached, and the other way.
  std::unique_ptr<juce::XmlElement> Whole() const;
  void TakeAttachment(const juce::XmlElement& sound);
  // For a sound that leaves it alone.
  void KeepAttachmentSettings(juce::XmlElement& sound) const;
  // Tells the host about each that changes, so never with the lock held.
  void MoveTo(const std::vector<float>& values);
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
  const Chances chances_;
  float amount_ = 1.0f;
  std::atomic<bool> fx_open_ = false;
  std::vector<float> before_;  // The last Randomize, or nothing.
  Attachment attachment_;
  Attachment blank_;  // Saved in its place while it is nothing.
  std::function<void(const Attachment&)> attachment_changed_ = [](const Attachment&) {};
  std::vector<juce::String> attachment_settings_;
  std::vector<float> loaded_;  // The sound as loaded, or nothing if it isn't known.
};

}  // namespace audio

#endif
