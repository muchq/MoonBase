#ifndef DOMAINS_MEDIA_LIBS_ENGINE_MESSAGES_H
#define DOMAINS_MEDIA_LIBS_ENGINE_MESSAGES_H

#include <juce_core/juce_core.h>

#include <cstdint>

#include "domains/media/libs/engine/devices.h"

namespace engine {

// What the app and the engine say to each other. Both are always of the same version.

// Where the engine finds these when it starts, as file descriptors.
constexpr int kChannelFile = 3, kBoardFile = 4;

enum class Kind : std::uint8_t {
  // To the engine:
  kLoad,  // The plug-in as XML, then its settings.
  kRemove,
  kPlay,    // A MIDI message.
  kListen,  // The plug-in that the keyboards play from now on.
  kChoose,  // What to play through and from. The first of all.
  kShow,    // Its window.
  kFetch,   // Every plug-in's latest settings, then kFetched.
  // To the app:
  kPlaying,
  kFailed,    // Why.
  kSettings,  // All of them.
  kDevices,
  kFetched,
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

}  // namespace engine

#endif
