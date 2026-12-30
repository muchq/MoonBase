#include "domains/media/libs/audio/app/player.h"

#include <algorithm>
#include <utility>

namespace audio {
namespace {

juce::PropertiesFile::Options Kept() {
  juce::PropertiesFile::Options options;
  options.millisecondsBeforeSaving = -1;  // Only by Save.
  return options;
}

}  // namespace

void Player::Sound::audioDeviceAboutToStart(juce::AudioIODevice* device) {
  AudioProcessorPlayer::audioDeviceAboutToStart(device);
  getMidiMessageCollector().addMessageToQueue(juce::MidiMessage::allControllersOff(1).withTimeStamp(
      juce::Time::getMillisecondCounterHiRes() * 0.001));
}

Player::Player(juce::AudioProcessor& synth, engine::MidiPorts& ports, const juce::File& file,
               std::unique_ptr<juce::AudioIODeviceType> outputs)
    : synth_(synth), file_(file, Kept()) {
  if (juce::MemoryBlock sound; sound.fromBase64Encoding(file_.getValue("sound")))
    synth_.setStateInformation(sound.getData(), static_cast<int>(sound.getSize()));

  synth_.addListener(this);
  sound_.setProcessor(&synth_);
  out_.emplace(sound_, file_.getValue("output"), std::max(0, file_.getIntValue("buffer")),
               std::move(outputs));
  in_.emplace(
      ports, juce::StringArray::fromLines(file_.getValue("inputs off")),
      [this](const auto& message) { sound_.getMidiMessageCollector().addMessageToQueue(message); });
  out_->on_change = in_->on_change = [this] { on_change(); };
  startTimer(engine::AudioOut::kTickMs);
}

Player::~Player() {
  out_->on_change = in_->on_change = [] {};
  synth_.removeListener(this);
  changed_ = true;  // Or something in it did without saying.
  Save();
  in_.reset();
  out_.reset();
  sound_.setProcessor(nullptr);
}

void Player::SetInput(const juce::String& name, bool on) {
  auto off = in_->off();
  off.removeString(name);
  if (!on) off.add(name);
  in_->TurnOff(std::move(off));
}

void Player::Tick() {
  Save();
  out_->Tick();
}

void Player::Save() {
  if (changed_.exchange(false)) {
    juce::MemoryBlock sound;
    synth_.getStateInformation(sound);
    file_.setValue("sound", sound.toBase64Encoding());
  }
  file_.setValue("output", out_->output());
  file_.setValue("buffer", out_->buffer());
  file_.setValue("inputs off", in_->off().joinIntoString("\n"));
  file_.saveIfNeeded();
}

}  // namespace audio
