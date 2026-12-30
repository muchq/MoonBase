#ifndef DOMAINS_MEDIA_LIBS_ENGINE_MESSAGES_H
#define DOMAINS_MEDIA_LIBS_ENGINE_MESSAGES_H

#include <juce_core/juce_core.h>

#include <cstdint>

namespace engine {

// What the app and the engine say to each other. Both are always of the same version.

// Where the engine finds these when it starts, as file descriptors.
constexpr int kChannelFile = 3, kBoardFile = 4;

enum class Kind : std::uint8_t {
  // To the engine:
  kSet,  // The plug-in as XML, then its settings.
  kRemove,
  kPlay,  // A MIDI message.
  // To the app:
  kPlaying,
  kFailed,    // Why.
  kSettings,  // All of them.
};

struct Message {
  Kind kind;
  int track;
  int request = 0;  // Which Set it is about.
  juce::MemoryBlock rest = {};
};

inline juce::MemoryBlock Pack(const Message& message) {
  juce::MemoryOutputStream out;
  out.writeByte(static_cast<char>(message.kind));
  out.writeInt(message.track);
  out.writeInt(message.request);
  out << message.rest;
  return out.getMemoryBlock();
}

inline Message Unpack(const juce::MemoryBlock& packed) {
  juce::MemoryInputStream in(packed, false);
  Message message{static_cast<Kind>(in.readByte()), in.readInt(), in.readInt()};
  in.readIntoMemoryBlock(message.rest);
  return message;
}

}  // namespace engine

#endif
