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
  juce::AudioBuffer<float> audio = {};
  // What came from outside for all of what is asked for at once, and all for the part that plays
  // now.
  juce::MidiBuffer midi = {}, now = {};
  NotePlayer player = {};
  int edit = 0;  // The last that `player` followed.

  void MakeRoom(int block) {
    audio.setSize(std::max(plugin.getTotalNumInputChannels(), plugin.getTotalNumOutputChannels()),
                  block);
    midi.ensureSize(NotePlayer::kRoom);
    now.ensureSize(NotePlayer::kRoom);
  }
};

Rack::Rack(Board& board) : board_(board) {
  Change([](Plan& plan) { plan.tempo = std::make_shared<const TempoMap>(); });
}

Rack::~Rack() = default;

void Rack::Prepare(double rate, int block) {
  {
    const std::scoped_lock lock(changing_);
    clock_.Retime(*owned_->tempo, rate);
  }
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
    unit->player.Forget();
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
  auto unit = std::unique_ptr<Unit>(new Unit{.number = number, .plugin = plugin});
  unit->MakeRoom(block_);
  plugin.setPlayHead(&place_);
  const std::scoped_lock lock(changing_);
  Change(
      [&](Plan& plan) { Compile(plan.parts.emplace_back(unit.get(), nullptr, 0), *plan.tempo); });
  all_[number] = std::move(unit);
}

void Rack::Remove(int number) {
  const auto unit = all_.find(number);
  if (unit == all_.end()) return;
  {
    const std::scoped_lock lock(changing_);
    notes_.erase(number);
    Change([&](Plan& plan) {
      std::erase_if(plan.parts, [&](const auto& part) { return part.unit == unit->second.get(); });
    });
  }
  unit->second->plugin.setPlayHead(nullptr);
  all_.erase(unit);
}

void Rack::SetNotes(int number, std::vector<Note> notes) {
  const std::scoped_lock lock(changing_);
  notes_[number] = std::move(notes);
  Change([&](Plan& plan) {
    for (auto& part : plan.parts)
      if (part.unit->number == number) Compile(part, *plan.tempo);
  });
}

void Rack::SetTimeline(const Timeline& timeline) {
  const std::scoped_lock lock(changing_);
  Change([&](Plan& plan) {
    if (timeline.tempo != timeline_.tempo) {
      plan.tempo = std::make_shared<const TempoMap>(timeline.tempo);
      ++plan.tempo_edit;
      for (auto& part : plan.parts) Compile(part, *plan.tempo);
    }
    plan.loop = timeline.loop;
    if (plan.loop && plan.loop->end - plan.loop->start < kShortestLoop) plan.loop.reset();
    if (!plan.loop) return;
    plan.loop->start = std::max(plan.loop->start, Tick{0});
    plan.loop_start = plan.tempo->SecondsAt(static_cast<double>(plan.loop->start));
    plan.loop_end = plan.tempo->SecondsAt(static_cast<double>(plan.loop->end));
  });
  timeline_ = timeline;
}

void Rack::PlaySong(double from) {
  const std::scoped_lock lock(changing_);
  Change([&](Plan& plan) {
    plan.playing = true;
    plan.from = std::max(from, 0.0);
    ++plan.start;
  });
}

void Rack::StopSong() {
  const std::scoped_lock lock(changing_);
  Change([](Plan& plan) {
    plan.playing = false;
    ++plan.start;
  });
}

void Rack::Compile(Plan::Part& part, const TempoMap& tempo) {
  part.cues = std::make_shared<const Cues>(engine::Compile(notes_[part.unit->number], tempo));
  part.edit = ++edits_;
}

void Rack::Change(const std::function<void(Plan&)>& change) {
  auto plan = owned_ == nullptr ? std::make_unique<Plan>() : std::make_unique<Plan>(*owned_);
  change(*plan);
  plan_ = plan.get();
  while (owned_ != nullptr && in_use_ == owned_.get())
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  owned_ = std::move(plan);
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
  // Said to be in use before it is known to be the latest, so Change can't miss it.
  const Plan* plan;
  do {
    plan = plan_;
    in_use_ = plan;
  } while (plan != plan_);
  Follow(*plan);

  int at = 0;  // Never back, so that no key is let go before it is pressed.
  waiting_.read(waiting_.getNumReady()).forEach([&](int i) {
    const auto& event = events_[static_cast<size_t>(i)];
    if (last_)
      at = static_cast<int>(std::clamp((event.time - *last_) * rate_, static_cast<double>(at),
                                       std::max(0.0, samples - 1.0)));
    for (const auto& [unit, cues, edit] : plan->parts)
      if (unit->number == event.number) unit->midi.addEvent(event.data.data(), event.size, at);
  });
  last_ = now;
  for (int start = 0; start < samples;) {
    const int length = UntilLoop(*plan, std::min(block_, samples - start));
    PlayBlock(*plan, out, channels, start, length);
    Move(*plan, length);
    start += length;
  }
  for (const auto& part : plan->parts) part.unit->midi.clear();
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

void Rack::Follow(const Plan& plan) {
  if (std::exchange(start_, plan.start) != plan.start) {
    playing_ = plan.playing;
    cut_ = true;
    if (playing_) {
      clock_.Start(*plan.tempo, plan.from);
      board_.position = plan.from;
    }
    board_.told = plan.start;
  } else if (tempo_edit_ != plan.tempo_edit) {
    clock_.Retime(*plan.tempo, rate_);
  }
  tempo_edit_ = plan.tempo_edit;
}

int Rack::UntilLoop(const Plan& plan, int samples) const {
  if (!playing_ || !plan.loop) return samples;
  const auto left = clock_.SampleOf(plan.loop_end) - clock_.played();
  return left > 0 ? static_cast<int>(std::min<std::int64_t>(left, samples)) : samples;
}

void Rack::Move(const Plan& plan, int samples) {
  if (!playing_) return;
  const bool before = clock_.SampleOf(plan.loop_end) > clock_.played();
  clock_.Advance(*plan.tempo, samples);
  if (plan.loop && before && clock_.SampleOf(plan.loop_end) == clock_.played()) {
    clock_.Wrap(plan.loop_end, plan.loop_start, plan.loop->start);
    cut_ = true;
  }
  board_.position = clock_.tick();
}

void Rack::PlayBlock(const Plan& plan, float* const* out, int channels, int start, int samples) {
  place_.info.setIsPlaying(playing_);
  place_.info.setIsLooping(plan.loop.has_value());
  place_.info.setBpm(plan.tempo->BpmAt(clock_.tick()));
  place_.info.setPpqPosition(clock_.tick() / static_cast<double>(kTicksPerBeat));
  place_.info.setTimeInSeconds(clock_.seconds());
  place_.info.setTimeInSamples(std::llround(clock_.seconds() * rate_));

  for (int c = 0; c < channels; ++c) juce::FloatVectorOperations::clear(out[c] + start, samples);
  for (const auto& [unit, cues, edit] : plan.parts) {
    juce::AudioBuffer<float> audio(unit->audio.getArrayOfWritePointers(),
                                   unit->audio.getNumChannels(), samples);
    audio.clear();
    unit->now.clear();
    unit->now.addEvents(unit->midi, start, samples, -start);
    const bool edited = std::exchange(unit->edit, edit) != edit;
    if (cut_) unit->player.LetGo(unit->now);
    if (playing_) {
      if (edited) unit->player.Follow(*cues, clock_, unit->now);
      unit->player.Play(*cues, clock_, samples, unit->now);
    }
    {
      const Running running(board_.audio, unit->number);
      unit->plugin.processBlock(audio, unit->now);
    }
    const int sides = std::min(2, unit->plugin.getTotalNumOutputChannels());
    for (int c = 0; sides > 0 && c < std::min(channels, 2); ++c)
      juce::FloatVectorOperations::add(out[c] + start, audio.getReadPointer(std::min(c, sides - 1)),
                                       samples);
  }
  cut_ = false;
}

}  // namespace engine
