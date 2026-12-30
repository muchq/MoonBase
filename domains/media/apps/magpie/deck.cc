#include "domains/media/apps/magpie/deck.h"

#include <cstdint>
#include <span>
#include <utility>

#include "domains/media/apps/magpie/files.h"
#include "domains/media/apps/magpie/patch.h"

namespace magpie {
namespace {

std::shared_ptr<const Recording> TheShinyThing() {
  static const auto recording = std::make_shared<const Recording>(Shiny());
  return recording;
}

std::span<const std::uint8_t> In(const void* data, size_t size) {
  return {static_cast<const std::uint8_t*>(data), size};
}

}  // namespace

Deck::Deck(audio::Presets& presets) : presets_(presets) {
  presets_.OnAttachment([this](const audio::Attachment& attachment) { Follow(attachment); },
                        {kOfTheRecording.begin(), kOfTheRecording.end()});
}

Deck::~Deck() {
  presets_.OnAttachment([](const audio::Attachment&) {});
}

juce::String Deck::Load(const juce::File& file) {
  if (file.getSize() > static_cast<juce::int64>(kLargestFile)) return "That file is over 32 MB";
  juce::MemoryBlock data;
  if (!file.loadFileAsData(data)) return "That file can't be opened";
  if (const auto problem = Decode(In(data.getData(), data.getSize())).problem; !problem.empty())
    return problem;
  presets_.Attach(
      {.name = file.getFileName(), .data = juce::Base64::toBase64(data.getData(), data.getSize())});
  return {};
}

void Deck::Eject() { presets_.Attach({}); }

Deck::Loaded Deck::loaded() const {
  const juce::ScopedLock lock(lock_);
  return loaded_;
}

void Deck::Follow(const audio::Attachment& attachment) {
  Loaded loaded{.recording = TheShinyThing(), .name = attachment.name, .problem = {}};
  if (attachment != audio::Attachment{}) {
    juce::MemoryOutputStream data;
    Decoded decoded;
    if (juce::Base64::convertFromBase64(data, attachment.data)) {
      decoded = Decode(In(data.getData(), data.getDataSize()));
    } else {
      decoded.problem = "What was saved is damaged";
    }
    loaded.problem = decoded.problem;
    loaded.recording = std::make_shared<const Recording>(AtFullLevel(std::move(decoded.samples)));
  }
  const juce::ScopedLock lock(lock_);
  next_.Give(loaded.recording);
  loaded_ = std::move(loaded);
}

}  // namespace magpie
