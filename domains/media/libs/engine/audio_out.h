#ifndef DOMAINS_MEDIA_LIBS_ENGINE_AUDIO_OUT_H
#define DOMAINS_MEDIA_LIBS_ENGINE_AUDIO_OUT_H

#include <juce_audio_devices/juce_audio_devices.h>

#include <atomic>
#include <functional>
#include <memory>
#include <vector>

namespace engine {

// Plays through the output that the player chose, or the system's while that isn't there. It never
// opens an audio input. For the message thread.
class AudioOut final : private juce::ChangeListener {
 public:
  // `sound` must outlive this. `output` is nothing for the system's, and `buffer` 0 for the
  // output's own. Without `outputs`, those of the system.
  AudioOut(juce::AudioIODeviceCallback& sound, const juce::String& output, int buffer,
           std::unique_ptr<juce::AudioIODeviceType> outputs = nullptr);
  ~AudioOut() override;

  // An output has changed, or what there are of them.
  std::function<void()> on_change = [] {};

  juce::StringArray Outputs() const;
  // The one that plays, or nothing if none does.
  juce::String Playing() const;
  double SampleRate() const;
  std::vector<int> BufferSizes() const;  // In samples.
  int BufferSize() const;

  // How much of the time that each block lasts it takes, where 1 is all of it.
  double Load() const { return devices_.getCpuUsage(); }

  void Choose(const juce::String& output, int buffer);
  // What was chosen. It is kept for when it comes back.
  const juce::String& output() const { return output_; }
  int buffer() const { return buffer_; }

  // Looks for what nothing tells of. Call it no sooner after the last than kTickMs.
  void Tick();
  static constexpr int kTickMs = 5000;  // Longer than any output takes to start.

 private:
  juce::String Wanted() const;
  void Open();
  // If there is a better one to play through than what does.
  void Follow();
  void changeListenerCallback(juce::ChangeBroadcaster*) override;

  // Passes the sound on, and moves for as long as it plays.
  class Pulse final : public juce::AudioIODeviceCallback {
   public:
    explicit Pulse(juce::AudioIODeviceCallback& sound) : sound_(sound) {}
    std::atomic<int> beats = 0;

   private:
    void audioDeviceAboutToStart(juce::AudioIODevice* device) override;
    void audioDeviceIOCallbackWithContext(
        const float* const* in, int ins, float* const* out, int outs, int samples,
        const juce::AudioIODeviceCallbackContext& context) override;
    void audioDeviceStopped() override { sound_.audioDeviceStopped(); }
    void audioDeviceError(const juce::String& error) override { sound_.audioDeviceError(error); }

    juce::AudioIODeviceCallback& sound_;
  };

  juce::String output_;
  int buffer_;
  Pulse pulse_;
  int beats_ = 0;  // As they were last.
  juce::AudioDeviceManager devices_;
  juce::String wanted_;        // As it was last.
  juce::StringArray outputs_;  // As they were last.
};

}  // namespace engine

#endif
