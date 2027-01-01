#ifndef DOMAINS_MEDIA_LIBS_ENGINE_MESSAGES_H
#define DOMAINS_MEDIA_LIBS_ENGINE_MESSAGES_H

#include <juce_core/juce_core.h>

#include <cstdint>
#include <vector>

#include "domains/media/libs/engine/chain.h"
#include "domains/media/libs/engine/curve.h"
#include "domains/media/libs/engine/devices.h"
#include "domains/media/libs/engine/job.h"
#include "domains/media/libs/engine/mix.h"
#include "domains/media/libs/engine/sound.h"
#include "domains/media/libs/engine/timeline.h"

namespace engine {

// What the app and the engine say to each other. Both are always of the same version.

// Where the engine finds these when it starts, as file descriptors.
constexpr int kChannelFile = 3, kBoardFile = 4;

enum class Kind : std::uint8_t {
  // To the engine:
  kLoad,     // The plug-in as XML, then its settings.
  kRestore,  // Settings, for one that is loaded, then kRestored.
  kRemove,
  kPlay,    // A MIDI message.
  kListen,  // The plug-in that the keyboards play from now on.
  kChoose,  // What to play through and from. The first of all.
  kShow,    // Its window.
  kFetch,   // The latest settings of these plug-ins, or of all if it names none, then kFetched.
  kNotes,   // All that it plays of the song.
  kSounds,  // The same of a track without a plug-in, by its number as a bus.
  kMix,     // Of a plug-in or, below 0, a bus or engine::kMix.
  kCurves,  // The same.
  kChains,  // All of them, by the plug-ins' numbers.
  kTimeline,
  kPlaySong,  // From where, in ticks.
  kCountIn,   // The same, after a bar of clicks.
  kStopSong,
  kRender,  // A job. The first and only one, to a process that does nothing else.
  // To the app:
  kPlaying,   // With what it Offers.
  kFailed,    // Why.
  kSettings,  // All of them, as they have changed.
  kTurned,    // The same after the number of the player's turn that did so, by its Turns.
  kDrifted,   // The same as kSettings, but it said nothing, and a curve has moved it.
  kOffers,    // Before those that were asked for, if they have changed.
  kTouched,   // The ID of a parameter that the player has taken hold of.
  kKeys,      // Those that are held, as in Engine::on_keys. It is about none of them.
  kUndo,      // The player has asked for it, or with a byte to do it again. It is about none.
  kDevices,
  kFetched,
  kRestored,  // All of its settings that came before this were of before.
  kRendered,  // Why it couldn't be, or nothing.
};

struct Message {
  Kind kind;
  int plugin;  // By the number it was loaded with, or 0 if it is about none. A fetch has its own.
  juce::MemoryBlock rest = {};
};

inline juce::MemoryBlock Pack(const Message& message) {
  juce::MemoryOutputStream out;
  out.writeByte(static_cast<char>(message.kind));
  out.writeInt(message.plugin);
  out << message.rest;
  return out.getMemoryBlock();
}

inline Message Unpack(const juce::MemoryBlock& packed) {
  juce::MemoryInputStream in(packed, false);
  Message message{static_cast<Kind>(in.readByte()), in.readInt()};
  in.readIntoMemoryBlock(message.rest);
  return message;
}

// Counted, as a name can have anything in it.
inline void Write(const juce::StringArray& names, juce::OutputStream& out) {
  out.writeInt(names.size());
  for (const auto& name : names) out.writeString(name);
}

inline juce::StringArray ReadNames(juce::InputStream& in) {
  juce::StringArray names;
  for (int left = in.readInt(); left > 0; --left) names.add(in.readString());
  return names;
}

inline juce::MemoryBlock Write(const Choice& choice) {
  juce::MemoryOutputStream out;
  out.writeString(choice.output);
  out.writeInt(choice.buffer);
  Write(choice.off, out);
  return out.getMemoryBlock();
}

inline Choice ReadChoice(const juce::MemoryBlock& written) {
  juce::MemoryInputStream in(written, false);
  Choice choice;
  choice.output = in.readString();
  choice.buffer = in.readInt();
  choice.off = ReadNames(in);
  return choice;
}

inline juce::MemoryBlock Write(const Devices& devices) {
  juce::MemoryOutputStream out;
  Write(devices.outputs, out);
  out.writeString(devices.playing);
  out.writeDouble(devices.rate);
  out.writeInt(devices.buffer);
  out.writeInt(static_cast<int>(devices.buffers.size()));
  for (const int buffer : devices.buffers) out.writeInt(buffer);
  out.writeInt(static_cast<int>(devices.inputs.size()));
  for (const auto& input : devices.inputs) {
    out.writeString(input.name);
    out.writeBool(input.on);
    out.writeInt(input.connected);
    out.writeInt(input.open);
  }
  return out.getMemoryBlock();
}

inline Devices ReadDevices(const juce::MemoryBlock& written) {
  juce::MemoryInputStream in(written, false);
  Devices devices;
  devices.outputs = ReadNames(in);
  devices.playing = in.readString();
  devices.rate = in.readDouble();
  devices.buffer = in.readInt();
  devices.buffers.resize(static_cast<size_t>(in.readInt()));
  for (int& buffer : devices.buffers) buffer = in.readInt();
  devices.inputs.resize(static_cast<size_t>(in.readInt()));
  for (auto& input : devices.inputs) {
    input.name = in.readString();
    input.on = in.readBool();
    input.connected = in.readInt();
    input.open = in.readInt();
  }
  return devices;
}

inline juce::MemoryBlock Write(const std::vector<Note>& notes) {
  juce::MemoryOutputStream out;
  for (const auto& note : notes) {
    out.writeInt64(note.start);
    out.writeInt64(note.length);
    out.writeByte(static_cast<char>(note.key));
    out.writeByte(static_cast<char>(note.velocity));
  }
  return out.getMemoryBlock();
}

inline std::vector<Note> ReadNotes(const juce::MemoryBlock& written) {
  juce::MemoryInputStream in(written, false);
  std::vector<Note> notes;
  while (!in.isExhausted()) {
    auto& note = notes.emplace_back();
    note.start = in.readInt64();
    note.length = in.readInt64();
    note.key = static_cast<std::uint8_t>(in.readByte());
    note.velocity = static_cast<std::uint8_t>(in.readByte());
  }
  return notes;
}

inline juce::MemoryBlock Write(const std::vector<Sound>& sounds) {
  juce::MemoryOutputStream out;
  for (const auto& sound : sounds) {
    out.writeString(sound.file.getFullPathName());
    out.writeInt64(sound.at);
    out.writeInt64(sound.length);
    out.writeDouble(sound.from);
    out.writeBool(sound.repeats);
  }
  return out.getMemoryBlock();
}

inline std::vector<Sound> ReadSounds(const juce::MemoryBlock& written) {
  juce::MemoryInputStream in(written, false);
  std::vector<Sound> sounds;
  while (!in.isExhausted()) {
    auto& sound = sounds.emplace_back();
    sound.file = juce::File(in.readString());
    sound.at = in.readInt64();
    sound.length = in.readInt64();
    sound.from = in.readDouble();
    sound.repeats = in.readBool();
  }
  return sounds;
}

inline juce::MemoryBlock Write(const Mix& mix) {
  juce::MemoryOutputStream out;
  out.writeDouble(mix.volume);
  out.writeDouble(mix.pan);
  out.writeBool(mix.mute);
  return out.getMemoryBlock();
}

inline Mix ReadMix(const juce::MemoryBlock& written) {
  juce::MemoryInputStream in(written, false);
  Mix mix;
  mix.volume = in.readDouble();
  mix.pan = in.readDouble();
  mix.mute = in.readBool();
  return mix;
}

inline void Write(const Curve& curve, juce::OutputStream& out) {
  out.writeInt(static_cast<int>(curve.size()));
  for (const auto& point : curve) {
    out.writeInt64(point.at);
    out.writeFloat(point.value);
  }
}

inline void Read(juce::InputStream& in, Curve& curve) {
  curve.resize(static_cast<size_t>(in.readInt()));
  for (auto& point : curve) {
    point.at = in.readInt64();
    point.value = in.readFloat();
  }
}

inline juce::MemoryBlock Write(const Curves& curves) {
  juce::MemoryOutputStream out;
  Write(curves.volume, out);
  Write(curves.pan, out);
  out.writeInt(static_cast<int>(curves.signals.size()));
  for (const auto& signal : curves.signals) {
    out.writeInt(signal.from);
    out.writeInt(signal.channel);
    out.writeByte(static_cast<char>(signal.to));
    out.writeString(juce::String::fromUTF8(signal.parameter.c_str()));
    out.writeFloat(signal.depth);
  }
  for (const auto& [id, curve] : curves.parameters) {
    out.writeString(juce::String::fromUTF8(id.c_str()));
    Write(curve, out);
  }
  return out.getMemoryBlock();
}

inline Curves ReadCurves(const juce::MemoryBlock& written) {
  juce::MemoryInputStream in(written, false);
  Curves curves;
  Read(in, curves.volume);
  Read(in, curves.pan);
  curves.signals.resize(static_cast<size_t>(in.readInt()));
  for (auto& signal : curves.signals) {
    signal.from = in.readInt();
    signal.channel = in.readInt();
    signal.to = static_cast<Signal::To>(in.readByte());
    signal.parameter = in.readString().toStdString();
    signal.depth = in.readFloat();
  }
  while (!in.isExhausted()) {
    const auto id = in.readString().toStdString();
    Read(in, curves.parameters[id]);
  }
  return curves;
}

struct Offers {
  bool sidechain = false;
  std::vector<Parameter> parameters = {};
  std::vector<std::string> outputs = {};  // The name of each channel.
  int main = 0;                           // How many of those, from the first, its main bus has.

  bool operator==(const Offers&) const = default;
};
inline juce::MemoryBlock Write(const Offers& offers) {
  juce::MemoryOutputStream out;
  out.writeBool(offers.sidechain);
  out.writeInt(offers.main);
  out.writeInt(static_cast<int>(offers.outputs.size()));
  for (const auto& output : offers.outputs) out.writeString(juce::String::fromUTF8(output.c_str()));
  for (const auto& [id, name, value] : offers.parameters) {
    out.writeString(juce::String::fromUTF8(id.c_str()));
    out.writeString(juce::String::fromUTF8(name.c_str()));
    out.writeFloat(value);
  }
  return out.getMemoryBlock();
}

inline Offers ReadOffers(const juce::MemoryBlock& written) {
  juce::MemoryInputStream in(written, false);
  Offers offers;
  offers.sidechain = in.readBool();
  offers.main = in.readInt();
  offers.outputs.resize(static_cast<size_t>(in.readInt()));
  for (auto& output : offers.outputs) output = in.readString().toStdString();
  while (!in.isExhausted()) {
    auto& [id, name, value] = offers.parameters.emplace_back();
    id = in.readString().toStdString();
    name = in.readString().toStdString();
    value = in.readFloat();
  }
  return offers;
}

inline void Write(const Send& send, juce::OutputStream& out) {
  out.writeInt(send.to);
  out.writeFloat(send.gain);
  Write(send.curve, out);
}

inline void Read(juce::InputStream& in, Send& send) {
  send.to = in.readInt();
  send.gain = in.readFloat();
  Read(in, send.curve);
}

// Where a chain, or what a job has for one, goes.
void WriteRoutes(const auto& of, juce::OutputStream& out) {
  Write(of.out, out);
  out.writeInt(static_cast<int>(of.sends.size()));
  for (const auto& send : of.sends) Write(send, out);
}

void ReadRoutes(juce::InputStream& in, auto& of) {
  Read(in, of.out);
  of.sends.resize(static_cast<size_t>(in.readInt()));
  for (auto& send : of.sends) Read(in, send);
}

inline juce::MemoryBlock Write(const Chains& chains) {
  juce::MemoryOutputStream out;
  for (const auto& [owner, chain] : chains) {
    out.writeInt(owner);
    out.writeBool(chain.silent);
    out.writeBool(chain.bus);
    out.writeBool(chain.signals);
    out.writeInt(static_cast<int>(chain.follows.size()));
    for (const int each : chain.follows) out.writeInt(each);
    WriteRoutes(chain, out);
    out.writeInt(static_cast<int>(chain.links.size()));
    for (const auto& link : chain.links) {
      out.writeInt(link.number);
      out.writeBool(link.on);
      out.writeInt(link.hears);
    }
  }
  return out.getMemoryBlock();
}

inline Chains ReadChains(const juce::MemoryBlock& written) {
  juce::MemoryInputStream in(written, false);
  Chains chains;
  while (!in.isExhausted()) {
    auto& chain = chains[in.readInt()];
    chain.silent = in.readBool();
    chain.bus = in.readBool();
    chain.signals = in.readBool();
    chain.follows.resize(static_cast<size_t>(in.readInt()));
    for (int& each : chain.follows) each = in.readInt();
    ReadRoutes(in, chain);
    chain.links.resize(static_cast<size_t>(in.readInt()));
    for (auto& link : chain.links) {
      link.number = in.readInt();
      link.on = in.readBool();
      link.hears = in.readInt();
    }
  }
  return chains;
}

inline juce::MemoryBlock Write(const Timeline& timeline) {
  juce::MemoryOutputStream out;
  const auto loop = timeline.loop.value_or(Loop());
  out.writeBool(timeline.loop.has_value());
  out.writeInt64(loop.start);
  out.writeInt64(loop.end);
  out.writeBool(timeline.metronome);
  out.writeInt(static_cast<int>(timeline.meters.size()));
  for (const auto& meter : timeline.meters) {
    out.writeInt64(meter.at);
    out.writeInt(meter.beats);
    out.writeInt(meter.unit);
  }
  for (const auto& tempo : timeline.tempo) {
    out.writeInt64(tempo.at);
    out.writeDouble(tempo.bpm);
  }
  return out.getMemoryBlock();
}

inline Timeline ReadTimeline(const juce::MemoryBlock& written) {
  juce::MemoryInputStream in(written, false);
  Timeline timeline;
  const bool loops = in.readBool();
  Loop loop;
  loop.start = in.readInt64();
  loop.end = in.readInt64();
  if (loops) timeline.loop = loop;
  timeline.metronome = in.readBool();
  timeline.meters.resize(static_cast<size_t>(in.readInt()));
  for (auto& meter : timeline.meters) {
    meter.at = in.readInt64();
    meter.beats = in.readInt();
    meter.unit = in.readInt();
  }
  while (!in.isExhausted()) {
    auto& tempo = timeline.tempo.emplace_back();
    tempo.at = in.readInt64();
    tempo.bpm = in.readDouble();
  }
  return timeline;
}

inline juce::MemoryBlock Write(double ticks) {
  juce::MemoryOutputStream out;
  out.writeDouble(ticks);
  return out.getMemoryBlock();
}

inline double ReadTicks(const juce::MemoryBlock& written) {
  return juce::MemoryInputStream(written, false).readDouble();
}

inline void Write(const juce::MemoryBlock& block, juce::OutputStream& out) {
  out.writeInt64(static_cast<juce::int64>(block.getSize()));
  out << block;
}

inline juce::MemoryBlock ReadBlock(juce::InputStream& in) {
  juce::MemoryBlock block;
  const auto size = in.readInt64();
  in.readIntoMemoryBlock(block, static_cast<ssize_t>(size));
  return block;
}

// Of a track or an effect.
void WritePlugin(const auto& of, juce::OutputStream& out) {
  out.writeString(of.plugin.createXml()->toString());
  Write(of.settings, out);
}

void ReadPlugin(juce::InputStream& in, auto& of) {
  if (const auto xml = juce::parseXML(in.readString())) of.plugin.loadFromXml(*xml);
  of.settings = ReadBlock(in);
}

inline void Write(const std::vector<Job::Effect>& effects, juce::OutputStream& out) {
  out.writeInt(static_cast<int>(effects.size()));
  for (const auto& effect : effects) {
    WritePlugin(effect, out);
    out.writeInt(effect.hears);
    Write(Write(effect.curves), out);
  }
}

inline std::vector<Job::Effect> ReadEffects(juce::InputStream& in) {
  std::vector<Job::Effect> effects(static_cast<size_t>(in.readInt()));
  for (auto& effect : effects) {
    ReadPlugin(in, effect);
    effect.hears = in.readInt();
    effect.curves = ReadCurves(ReadBlock(in));
  }
  return effects;
}

inline juce::MemoryBlock Write(const Job& job) {
  juce::MemoryOutputStream out;
  Write(Write(job.timeline), out);
  out.writeInt64(job.from);
  out.writeInt64(job.to);
  out.writeBool(job.rings);
  out.writeDouble(job.rate);
  out.writeInt(static_cast<int>(job.tracks.size()));
  for (const auto& track : job.tracks) {
    WritePlugin(track, out);
    Write(Write(track.notes), out);
    Write(Write(track.mix), out);
    Write(track.effects, out);
    WriteRoutes(track, out);
    Write(Write(track.curves), out);
    out.writeBool(track.signals);
  }
  out.writeInt(static_cast<int>(job.buses.size()));
  for (const auto& bus : job.buses) {
    Write(Write(bus.mix), out);
    Write(bus.effects, out);
    WriteRoutes(bus, out);
    Write(Write(bus.curves), out);
    Write(Write(bus.sounds), out);
  }
  Write(job.effects, out);
  Write(Write(job.mix), out);
  Write(Write(job.curves), out);
  for (const auto& output : job.outputs) {
    out.writeString(output.file.getFullPathName());
    out.writeInt(output.track);
  }
  return out.getMemoryBlock();
}

inline Job ReadJob(const juce::MemoryBlock& written) {
  juce::MemoryInputStream in(written, false);
  Job job;
  job.timeline = ReadTimeline(ReadBlock(in));
  job.from = in.readInt64();
  job.to = in.readInt64();
  job.rings = in.readBool();
  job.rate = in.readDouble();
  job.tracks.resize(static_cast<size_t>(in.readInt()));
  for (auto& track : job.tracks) {
    ReadPlugin(in, track);
    track.notes = ReadNotes(ReadBlock(in));
    track.mix = ReadMix(ReadBlock(in));
    track.effects = ReadEffects(in);
    ReadRoutes(in, track);
    track.curves = ReadCurves(ReadBlock(in));
    track.signals = in.readBool();
  }
  job.buses.resize(static_cast<size_t>(in.readInt()));
  for (auto& bus : job.buses) {
    bus.mix = ReadMix(ReadBlock(in));
    bus.effects = ReadEffects(in);
    ReadRoutes(in, bus);
    bus.curves = ReadCurves(ReadBlock(in));
    bus.sounds = ReadSounds(ReadBlock(in));
  }
  job.effects = ReadEffects(in);
  job.mix = ReadMix(ReadBlock(in));
  job.curves = ReadCurves(ReadBlock(in));
  while (!in.isExhausted()) {
    auto& output = job.outputs.emplace_back();
    output.file = juce::File(in.readString());
    output.track = in.readInt();
  }
  return job;
}

}  // namespace engine

#endif
