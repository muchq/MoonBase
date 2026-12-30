#include "domains/media/libs/audio/app/player.h"

#include <algorithm>
#include <set>
#include <utility>

namespace audio {
namespace {

// Longer than any output takes to start.
constexpr int kTickMs = 5000;

juce::PropertiesFile::Options Kept() {
  juce::PropertiesFile::Options options;
  options.millisecondsBeforeSaving = -1;  // Only by Save.
  return options;
}

double Now() { return juce::Time::getMillisecondCounterHiRes() * 0.001; }

juce::MidiMessage AtRest() { return juce::MidiMessage::allControllersOff(1).withTimeStamp(Now()); }

}  // namespace

void Player::Output::audioDeviceAboutToStart(juce::AudioIODevice* device) {
  AudioProcessorPlayer::audioDeviceAboutToStart(device);
  getMidiMessageCollector().addMessageToQueue(AtRest());
  ++beats;
}

void Player::Output::audioDeviceIOCallbackWithContext(
    const float* const* in, int ins, float* const* out, int outs, int samples,
    const juce::AudioIODeviceCallbackContext& context) {
  ++beats;
  AudioProcessorPlayer::audioDeviceIOCallbackWithContext(in, ins, out, outs, samples, context);
}

Player::Player(juce::AudioProcessor& synth, MidiPorts& ports, const juce::File& file,
               std::unique_ptr<juce::AudioIODeviceType> outputs)
    : synth_(synth),
      ports_(ports),
      file_(file, Kept()),
      output_(file_.getValue("output")),
      buffer_(std::max(0, file_.getIntValue("buffer"))),
      off_(juce::StringArray::fromLines(file_.getValue("inputs off"))) {
  if (juce::MemoryBlock sound; sound.fromBase64Encoding(file_.getValue("sound")))
    synth_.setStateInformation(sound.getData(), static_cast<int>(sound.getSize()));

  player_.setProcessor(&synth_);
  devices_.addAudioCallback(&player_);
  if (outputs != nullptr) devices_.addAudioDeviceType(std::move(outputs));
  devices_.getAvailableDeviceTypes();  // Looks for them.
  OpenOutput();
  devices_.addChangeListener(this);

  keyboard_.addListener(this);
  ports_.on_change = [this] { OpenInputs(); };
  OpenInputs();
  startTimer(kTickMs);
}

Player::~Player() {
  ports_.on_change = [] {};
  inputs_.clear();
  keyboard_.removeListener(this);
  devices_.removeChangeListener(this);
  devices_.removeAudioCallback(&player_);
  player_.setProcessor(nullptr);
  Save();
}

juce::StringArray Player::Outputs() const {
  const auto* const type = devices_.getCurrentDeviceTypeObject();
  return type == nullptr ? juce::StringArray() : type->getDeviceNames(false);
}

juce::String Player::Playing() const {
  const auto* const device = devices_.getCurrentAudioDevice();
  return device == nullptr ? juce::String() : device->getName();
}

juce::String Player::Wanted() const {
  const auto names = Outputs();
  if (names.contains(output_)) return output_;
  const auto* const type = devices_.getCurrentDeviceTypeObject();
  return type == nullptr ? juce::String() : names[type->getDefaultDeviceIndex(false)];
}

void Player::OpenOutput() {
  const auto open = [&](const juce::String& name) {
    juce::AudioDeviceManager::AudioDeviceSetup setup;
    setup.outputDeviceName = name;
    setup.bufferSize = buffer_;
    devices_.setAudioDeviceSetup(setup, false);
    return Playing().isNotEmpty();
  };
  outputs_ = Outputs();
  wanted_ = Wanted();
  if (open(wanted_)) return;
  for (const auto& name : outputs_)
    if (open(name)) return;
}

void Player::SetOutput(const juce::String& name) {
  output_ = name;
  OpenOutput();
  on_change();
}

double Player::SampleRate() const {
  auto* const device = devices_.getCurrentAudioDevice();
  return device == nullptr ? 0.0 : device->getCurrentSampleRate();
}

int Player::BufferSize() const {
  auto* const device = devices_.getCurrentAudioDevice();
  return device == nullptr ? 0 : device->getCurrentBufferSizeSamples();
}

std::vector<int> Player::BufferSizes() const {
  auto* const device = devices_.getCurrentAudioDevice();
  if (device == nullptr) return {};
  std::vector<int> sizes;
  for (const int size : device->getAvailableBufferSizes())
    if ((size >= 64 && size <= 2048 && juce::isPowerOfTwo(size)) || size == BufferSize())
      sizes.push_back(size);
  return sizes;
}

void Player::SetBufferSize(int samples) {
  buffer_ = samples;
  OpenOutput();
  on_change();
}

void Player::FollowOutput() {
  // Only when something has changed, as one that won't open would be tried for ever.
  const bool changed = Outputs() != outputs_ || Wanted() != wanted_;
  if (changed && (Playing().isEmpty() || Playing() != Wanted())) OpenOutput();
  outputs_ = Outputs();
  wanted_ = Wanted();
}

// JUCE calls this for what this class does too, when there is nothing left to do.
void Player::changeListenerCallback(juce::ChangeBroadcaster*) {
  FollowOutput();
  on_change();
}

std::vector<Player::Input> Player::Inputs() {
  std::vector<Input> all;
  for (const auto& device : ports_.Available()) {
    auto input = std::ranges::find(all, device.name, &Input::name);
    if (input == all.end())
      input = all.insert(all.end(), {device.name, !off_.contains(device.name), 0, 0});
    ++input->connected;
    input->open += inputs_.contains(device.identifier);
  }
  return all;
}

void Player::SetInput(const juce::String& name, bool on) {
  off_.removeString(name);
  if (!on) off_.add(name);
  OpenInputs();
}

void Player::OpenInputs() {
  std::set<juce::String> wanted;  // By ID.
  for (const auto& device : ports_.Available())
    if (!off_.contains(device.name)) wanted.insert(device.identifier);
  for (auto it = inputs_.begin(); it != inputs_.end();) {
    if (wanted.contains(it->first) && it->second.connection->alive()) {
      ++it;
      continue;
    }
    const int channel = it->second.channel;
    it = inputs_.erase(it);  // First, so that nothing more comes from it.
    keyboard_.allNotesOff(channel);
    Rest(channel);
  }
  for (const auto& id : wanted) {
    if (inputs_.contains(id)) continue;
    int channel = kFirstInput;
    // More than there are channels for share the last.
    while (channel < kLastInput && std::ranges::any_of(inputs_, [&](const auto& open) {
             return open.second.channel == channel;
           }))
      ++channel;
    if (auto port =
            ports_.Open(id, [this, channel](const auto& message) { Receive(channel, message); }))
      inputs_[id] = {channel, std::move(port)};
  }
  on_change();
}

void Player::Receive(int channel, const juce::MidiMessage& message) {
  if (message.getRawDataSize() > 3) return;  // No synth here uses them.
  if (message.isNoteOn())
    return keyboard_.noteOn(channel, message.getNoteNumber(), message.getFloatVelocity());
  if (message.isNoteOff())
    return keyboard_.noteOff(channel, message.getNoteNumber(), message.getFloatVelocity());
  if (message.isAllNotesOff()) return keyboard_.allNotesOff(channel);
  if (message.isResetAllControllers()) return Rest(channel);
  if (message.isAllSoundOff()) keyboard_.allNotesOff(0);  // Everyone's, as nothing sounds.

  const std::scoped_lock lock(controls_lock_);
  auto& controls = controls_[static_cast<size_t>(channel)];
  if (message.isPitchWheel()) controls.bend = {message.getPitchWheelValue(), ++moves_};
  if (message.isControllerOfType(1)) controls.wheel = {message.getControllerValue(), ++moves_};
  if (message.isControllerOfType(64)) {
    controls.pedal = message.getControllerValue() >= 64;
    if (!controls.pedal && std::ranges::any_of(controls_, &Controls::pedal)) return;
  }
  Send(message);
}

void Player::Rest(int channel) {
  const std::scoped_lock lock(controls_lock_);
  const auto was = std::exchange(controls_[static_cast<size_t>(channel)], {});
  const auto let_go = [&](Controls::Wheel Controls::*wheel, const auto& message) {
    const auto moved = [&](const Controls& each) { return (each.*wheel).moved; };
    const auto last = (*std::ranges::max_element(controls_, {}, moved)).*wheel;
    if ((was.*wheel).moved > last.moved && (was.*wheel).at != last.at) Send(message(last.at));
  };
  let_go(&Controls::bend, [](int to) { return juce::MidiMessage::pitchWheel(1, to); });
  let_go(&Controls::wheel, [](int to) { return juce::MidiMessage::controllerEvent(1, 1, to); });
  if (was.pedal && std::ranges::none_of(controls_, &Controls::pedal))
    Send(juce::MidiMessage::controllerEvent(1, 64, 0));
}

void Player::Send(const juce::MidiMessage& message) {
  player_.getMidiMessageCollector().addMessageToQueue(message.withTimeStamp(Now()));
}

void Player::handleNoteOn(juce::MidiKeyboardState*, int, int note, float velocity) {
  Send(juce::MidiMessage::noteOn(1, note, velocity));
}

// It has gone from the channel that let go of it by now.
void Player::handleNoteOff(juce::MidiKeyboardState*, int, int note, float velocity) {
  if (!keyboard_.isNoteOnForChannels(0xffff, note))
    Send(juce::MidiMessage::noteOff(1, note, velocity));
}

void Player::Tick() {
  Save();
  // Nothing says that one has stopped on Linux, or that a Mac has another for its own.
  if (Playing().isNotEmpty() && player_.beats == beats_) {
    devices_.closeAudioDevice();  // Or it would count as open already.
    OpenOutput();
    on_change();
  } else {
    FollowOutput();
  }
  beats_ = player_.beats;
}

void Player::Save() {
  juce::MemoryBlock sound;
  synth_.getStateInformation(sound);
  file_.setValue("sound", sound.toBase64Encoding());
  file_.setValue("output", output_);
  file_.setValue("buffer", buffer_);
  file_.setValue("inputs off", off_.joinIntoString("\n"));
  file_.saveIfNeeded();
}

}  // namespace audio
