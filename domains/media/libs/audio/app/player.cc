#include "domains/media/libs/audio/app/player.h"

#include <algorithm>
#include <utility>

namespace audio {
namespace {

constexpr int kSaveEveryMs = 5000;

juce::PropertiesFile::Options Kept() {
  juce::PropertiesFile::Options options;
  options.millisecondsBeforeSaving = -1;  // Only by Save.
  return options;
}

double Now() { return juce::Time::getMillisecondCounterHiRes() * 0.001; }

}  // namespace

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
  outputs_ = Outputs();
  juce::AudioDeviceManager::AudioDeviceSetup setup;
  setup.outputDeviceName = Wanted();
  setup.bufferSize = buffer_;
  devices_.initialise(0, 2, nullptr, false, {}, &setup);
  if (Playing().isEmpty()) OpenOutput();
  devices_.addChangeListener(this);

  keyboard_.addListener(this);
  ports_.on_change = [this] { OpenInputs(); };
  OpenInputs();
  startTimer(kSaveEveryMs);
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
  if (open(Wanted())) return;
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

// JUCE calls this for what this class does too, when there is nothing left to do.
void Player::changeListenerCallback(juce::ChangeBroadcaster*) {
  // One that has come or gone may be the one to play through. Only then, as one that won't open
  // would be tried for ever.
  if (Outputs() != outputs_ && (Playing().isEmpty() || Playing() != Wanted())) OpenOutput();
  outputs_ = Outputs();
  on_change();
}

std::vector<Player::Input> Player::Inputs() {
  std::vector<Input> all;
  for (const auto& device : ports_.Available())
    if (std::ranges::none_of(all, [&](const Input& input) { return input.name == device.name; }))
      all.push_back(
          {device.name, !off_.contains(device.name), inputs_.contains(device.identifier)});
  return all;
}

void Player::SetInput(const juce::String& name, bool on) {
  off_.removeString(name);
  if (!on) off_.add(name);
  OpenInputs();
}

void Player::OpenInputs() {
  std::map<juce::String, juce::String> wanted;  // Names by ID.
  for (const auto& device : ports_.Available())
    if (!off_.contains(device.name)) wanted[device.identifier] = device.name;
  if (std::erase_if(inputs_, [&](const auto& open) { return !wanted.contains(open.first); }) > 0)
    LetGo();
  for (const auto& [id, name] : wanted) {
    if (inputs_.contains(id)) continue;
    if (auto port = ports_.Open(id, [this](const auto& message) { Receive(message); }))
      inputs_[id] = std::move(port);
  }
  on_change();
}

void Player::Receive(const juce::MidiMessage& message) {
  if (message.getRawDataSize() > 3) return;  // No synth here uses them.
  const int channel = message.getChannel();
  if (message.isNoteOn())
    return keyboard_.noteOn(channel, message.getNoteNumber(), message.getFloatVelocity());
  if (message.isNoteOff())
    return keyboard_.noteOff(channel, message.getNoteNumber(), message.getFloatVelocity());
  if (message.isAllNotesOff() || message.isAllSoundOff()) keyboard_.allNotesOff(channel);
  player_.getMidiMessageCollector().addMessageToQueue(message.withTimeStamp(Now()));
}

void Player::LetGo() {
  keyboard_.allNotesOff(0);
  player_.getMidiMessageCollector().addMessageToQueue(
      juce::MidiMessage::allControllersOff(1).withTimeStamp(Now()));
}

void Player::handleNoteOn(juce::MidiKeyboardState*, int channel, int note, float velocity) {
  player_.getMidiMessageCollector().addMessageToQueue(
      juce::MidiMessage::noteOn(channel, note, velocity).withTimeStamp(Now()));
}

void Player::handleNoteOff(juce::MidiKeyboardState*, int channel, int note, float velocity) {
  player_.getMidiMessageCollector().addMessageToQueue(
      juce::MidiMessage::noteOff(channel, note, velocity).withTimeStamp(Now()));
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
