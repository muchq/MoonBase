#include "domains/media/libs/engine/rack.h"

#include <algorithm>
#include <chrono>
#include <thread>
#include <utility>

#include "domains/media/libs/engine/loader.h"

namespace engine {

struct Rack::Unit {
  int number;
  juce::AudioProcessor& plugin;
  juce::AudioBuffer<float> audio;
  // For all of what is asked for at once, and for the part of it that plays now.
  juce::MidiBuffer midi, now;

  void MakeRoom(int block) {
    audio.setSize(std::max(plugin.getTotalNumInputChannels(), plugin.getTotalNumOutputChannels()),
                  block);
    midi.ensureSize(kMostEvents * 16);
    now.ensureSize(kMostEvents * 16);
  }
};

Rack::Rack(Board& board) : board_(board) { Swap(std::make_unique<Units>()); }

Rack::~Rack() = default;

void Rack::Prepare(double rate, int block) {
  rate_ = rate;
  block_ = block;
  {
    const std::scoped_lock lock(sending_);
    waiting_.reset();
  }
  last_.reset();
  for (const auto& [number, unit] : all_) {
    const Running running(board_.message, number);
    unit->plugin.releaseResources();
    engine::Prepare(unit->plugin, rate, block);
    unit->MakeRoom(block);
    unit->midi.clear();
    unit->midi.addEvent(juce::MidiMessage::allNotesOff(1), 0);
    // Each on its own too, as a plug-in may not know the message for all of them.
    unit->midi.addEvent(juce::MidiMessage::controllerEvent(1, 64, 0), 0);
    unit->midi.addEvent(juce::MidiMessage::controllerEvent(1, 1, 0), 0);
    unit->midi.addEvent(juce::MidiMessage::pitchWheel(1, 8192), 0);
    unit->midi.addEvent(juce::MidiMessage::allControllersOff(1), 0);
  }
}

void Rack::Add(int number, juce::AudioProcessor& plugin) {
  auto unit = std::unique_ptr<Unit>(new Unit{number, plugin, {}, {}, {}});
  unit->MakeRoom(block_);
  auto units = std::make_unique<Units>(*owned_);
  units->push_back(unit.get());
  all_[number] = std::move(unit);
  Swap(std::move(units));
}

void Rack::Remove(int number) {
  auto units = std::make_unique<Units>(*owned_);
  std::erase_if(*units, [&](const Unit* unit) { return unit->number == number; });
  Swap(std::move(units));
  all_.erase(number);
}

void Rack::Swap(std::unique_ptr<const Units> units) {
  units_ = units.get();
  while (owned_ != nullptr && in_use_ == owned_.get())
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  owned_ = std::move(units);
}

void Rack::Send(int number, const juce::MidiMessage& message) {
  const int size = message.getRawDataSize();
  if (size > static_cast<int>(Event().data.size())) return;
  Event event{number, size, message.getTimeStamp(), {}};
  std::copy_n(message.getRawData(), size, event.data.begin());
  const std::scoped_lock lock(sending_);
  waiting_.write(1).forEach([&](int i) { events_[static_cast<size_t>(i)] = event; });
}

void Rack::Play(float* const* out, int channels, int samples, double now) {
  const juce::ScopedNoDenormals no_denormals;
  // Said to be in use before it is known to be the latest, so Swap can't miss it.
  const Units* units;
  do {
    units = units_;
    in_use_ = units;
  } while (units != units_);

  int at = 0;  // Never back, so that no key is let go before it is pressed.
  waiting_.read(waiting_.getNumReady()).forEach([&](int i) {
    const auto& event = events_[static_cast<size_t>(i)];
    if (last_)
      at = static_cast<int>(std::clamp((event.time - *last_) * rate_, static_cast<double>(at),
                                       std::max(0.0, samples - 1.0)));
    for (auto* const unit : *units)
      if (unit->number == event.number) unit->midi.addEvent(event.data.data(), event.size, at);
  });
  last_ = now;
  for (int start = 0; start < samples; start += block_)
    PlayBlock(*units, out, channels, start, std::min(block_, samples - start));
  for (auto* const unit : *units) unit->midi.clear();
  in_use_ = nullptr;

  float peak = 0.0f;
  for (int c = 0; c < channels; ++c) {
    const auto range = juce::FloatVectorOperations::findMinAndMax(out[c], samples);
    peak = std::max({peak, -range.getStart(), range.getEnd()});
  }
  // The app may take the last one at any moment.
  float last = board_.peak;
  while (peak > last && !board_.peak.compare_exchange_weak(last, peak)) {
  }
}

void Rack::PlayBlock(const Units& units, float* const* out, int channels, int start, int samples) {
  for (int c = 0; c < channels; ++c) juce::FloatVectorOperations::clear(out[c] + start, samples);
  for (auto* const unit : units) {
    juce::AudioBuffer<float> audio(unit->audio.getArrayOfWritePointers(),
                                   unit->audio.getNumChannels(), samples);
    audio.clear();
    unit->now.clear();
    unit->now.addEvents(unit->midi, start, samples, -start);
    {
      const Running running(board_.audio, unit->number);
      unit->plugin.processBlock(audio, unit->now);
    }
    const int sides = std::min(2, unit->plugin.getTotalNumOutputChannels());
    for (int c = 0; sides > 0 && c < std::min(channels, 2); ++c)
      juce::FloatVectorOperations::add(out[c] + start, audio.getReadPointer(std::min(c, sides - 1)),
                                       samples);
  }
}

}  // namespace engine
