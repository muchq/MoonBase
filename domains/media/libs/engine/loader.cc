#include "domains/media/libs/engine/loader.h"

#include <vector>

namespace engine {

void Prepare(juce::AudioProcessor& plugin, double rate, int block) {
  plugin.prepareToPlay(rate, block);
  // JUCE's lists of notes grow as they fill, and stay that size. This is as many as they take
  // in a block, all of them releases of notes that aren't held. A block of no samples sends them,
  // and moves nothing on.
  constexpr int kMostEvents = 2048;
  juce::MidiBuffer midi;
  if (plugin.acceptsMidi())
    for (int i = 0; i < kMostEvents; ++i)
      midi.addEvent(juce::MidiMessage::noteOff(1 + i / 128, i % 128), 0);
  juce::AudioBuffer<float> audio(
      juce::jmax(plugin.getTotalNumInputChannels(), plugin.getTotalNumOutputChannels()), 0);
  audio.clear();
  plugin.processBlock(audio, midi);
  // Started again, so that the settings it is given next are the first it plays.
  plugin.releaseResources();
  plugin.prepareToPlay(rate, block);
}

bool HasSidechain(const juce::AudioProcessor& plugin) {
  return plugin.getBusCount(true) > 1 && plugin.getChannelCountOfBus(true, 0) > 0;
}

namespace {

// A VST3 has one for each controller that it hears, but JUCE passes those on as MIDI.
bool IsController(const juce::AudioProcessorParameter& parameter) {
  const auto name = parameter.getName(64);
  return name.startsWith("MIDI ") && name.contains("CC");
}

}  // namespace

std::vector<juce::HostedAudioProcessorParameter*> Automatable(const juce::AudioProcessor& plugin) {
  std::vector<juce::HostedAudioProcessorParameter*> all;
  for (auto* const each : plugin.getParameters())
    if (auto* const parameter = dynamic_cast<juce::HostedAudioProcessorParameter*>(each);
        parameter != nullptr && parameter->isAutomatable() && !IsController(*parameter))
      all.push_back(parameter);
  return all;
}

void SetSidechain(juce::AudioProcessor& plugin, bool on, double rate, int block) {
  if (!HasSidechain(plugin) || (plugin.getChannelCountOfBus(true, 1) > 0) == on) return;
  plugin.releaseResources();
  auto layout = plugin.getBusesLayout();
  auto& sidechain = layout.inputBuses.getReference(1);
  using Set = juce::AudioChannelSet;
  for (const auto& each : on ? std::vector{Set::stereo(), Set::mono()} : std::vector{Set()}) {
    sidechain = each;
    if (plugin.setBusesLayout(layout)) break;
  }
  Prepare(plugin, rate, block);
}

bool HasOutputsToSet(const juce::AudioProcessor& plugin, bool all) {
  for (int number = 0; number < plugin.getBusCount(false); ++number)
    if (const auto* const bus = plugin.getBus(false, number);
        bus->isEnabled() != (all || bus->isEnabledByDefault()))
      return true;
  return false;
}

void SetOutputs(juce::AudioProcessor& plugin, bool all, double rate, int block) {
  if (!HasOutputsToSet(plugin, all)) return;
  plugin.releaseResources();
  for (int number = 0; number < plugin.getBusCount(false); ++number) {
    auto layout = plugin.getBusesLayout();
    const auto* const bus = plugin.getBus(false, number);
    layout.outputBuses.getReference(number) = all || bus->isEnabledByDefault()
                                                  ? bus->getLastEnabledLayout()
                                                  : juce::AudioChannelSet::disabled();
    plugin.setBusesLayout(layout);
  }
  Prepare(plugin, rate, block);
}

std::unique_ptr<juce::AudioPluginInstance> Load(juce::AudioPluginFormat& format,
                                                const juce::PluginDescription& plugin, double rate,
                                                int block, juce::String& error, Pace pace) {
  auto loaded = format.createInstanceFromDescription(plugin, rate, block, error);
  if (loaded == nullptr) return nullptr;
  loaded->setNonRealtime(pace == Pace::kOffline);
  Prepare(*loaded, rate, block);
  return loaded;
}

std::unique_ptr<juce::AudioPluginInstance> Load(const juce::AudioPluginFormatManager& formats,
                                                const juce::PluginDescription& plugin,
                                                const juce::MemoryBlock& settings, double rate,
                                                int block, juce::String& error, Pace pace) {
  error = "There is nothing here that plays " + plugin.pluginFormatName;
  for (auto* const format : formats.getFormats()) {
    if (format->getName() != plugin.pluginFormatName) continue;
    auto loaded = Load(*format, plugin, rate, block, error, pace);
    if (loaded == nullptr) continue;
    if (!settings.isEmpty())
      loaded->setStateInformation(settings.getData(), static_cast<int>(settings.getSize()));
    return loaded;
  }
  return nullptr;
}

}  // namespace engine
