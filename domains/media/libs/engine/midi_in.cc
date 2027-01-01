#include "domains/media/libs/engine/midi_in.h"

#include <algorithm>
#include <set>
#include <utility>

namespace engine {

MidiIn::MidiIn(MidiPorts& ports, juce::StringArray off, Send send, std::atomic<bool>* received)
    : ports_(ports), off_(std::move(off)), received_(received), send_(std::move(send)) {
  keyboard_.addListener(this);
  ports_.on_change = [this] { Open(); };
  Open();
}

MidiIn::~MidiIn() {
  ports_.on_change = [] {};
  inputs_.clear();
  keyboard_.removeListener(this);
}

std::vector<Input> MidiIn::Inputs() {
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

void MidiIn::TurnOff(juce::StringArray names) {
  off_ = std::move(names);
  Open();
}

void MidiIn::Open() {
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

void MidiIn::Receive(int channel, const juce::MidiMessage& message) {
  // Many keyboards send these two all the time.
  if (received_ != nullptr && !message.isMidiClock() && !message.isActiveSense()) *received_ = true;
  if (message.getRawDataSize() > 3) return;  // Nothing here uses them.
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
  Pass(message);
}

void MidiIn::Rest(int channel) {
  const std::scoped_lock lock(controls_lock_);
  const auto was = std::exchange(controls_[static_cast<size_t>(channel)], {});
  const auto let_go = [&](Controls::Wheel Controls::*wheel, const auto& message) {
    const auto moved = [&](const Controls& each) { return (each.*wheel).moved; };
    const auto last = (*std::ranges::max_element(controls_, {}, moved)).*wheel;
    if ((was.*wheel).moved > last.moved && (was.*wheel).at != last.at) Pass(message(last.at));
  };
  let_go(&Controls::bend, [](int to) { return juce::MidiMessage::pitchWheel(1, to); });
  let_go(&Controls::wheel, [](int to) { return juce::MidiMessage::controllerEvent(1, 1, to); });
  if (was.pedal && std::ranges::none_of(controls_, &Controls::pedal))
    Pass(juce::MidiMessage::controllerEvent(1, 64, 0));
}

void MidiIn::Pass(juce::MidiMessage message) {
  const std::scoped_lock lock(send_lock_);
  Say(std::move(message));
}

void MidiIn::Say(juce::MidiMessage message) {
  message.setChannel(1);
  send_(message.withTimeStamp(juce::Time::getMillisecondCounterHiRes() * 0.001));
}

void MidiIn::SendTo(Send send) {
  const std::scoped_lock lock(controls_lock_, send_lock_);
  controls_ = {};
  for (int note = 0; note < 128; ++note)
    if (std::exchange(holding_[static_cast<size_t>(note)], {}).any())
      Say(juce::MidiMessage::noteOff(1, note));
  // Each on its own, as a plug-in may not know the message for all of them.
  Say(juce::MidiMessage::controllerEvent(1, 64, 0));
  Say(juce::MidiMessage::controllerEvent(1, 1, 0));
  Say(juce::MidiMessage::pitchWheel(1, kStraight));
  send_ = std::move(send);
}

void MidiIn::handleNoteOn(juce::MidiKeyboardState*, int channel, int note, float velocity) {
  const std::scoped_lock lock(send_lock_);
  holding_[static_cast<size_t>(note)].set(static_cast<size_t>(channel));
  Say(juce::MidiMessage::noteOn(1, note, velocity));
}

void MidiIn::handleNoteOff(juce::MidiKeyboardState*, int channel, int note, float velocity) {
  const std::scoped_lock lock(send_lock_);
  auto& holding = holding_[static_cast<size_t>(note)];
  if (!holding.test(static_cast<size_t>(channel))) return;  // Pressed for the last instrument.
  holding.reset(static_cast<size_t>(channel));
  if (holding.none()) Say(juce::MidiMessage::noteOff(1, note, velocity));
}

}  // namespace engine
