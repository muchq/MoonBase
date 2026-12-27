#include "domains/media/libs/audio/dsp/note_stack.h"

#include <algorithm>

namespace audio {

void NoteStack::Press(int note) {
  Release(note);
  notes_[static_cast<size_t>(count_++)] = static_cast<std::uint8_t>(note);
}

bool NoteStack::Release(int note) {
  const auto end = notes_.begin() + count_;
  if (std::remove(notes_.begin(), end, static_cast<std::uint8_t>(note)) == end) return false;
  --count_;
  return true;
}

}  // namespace audio
