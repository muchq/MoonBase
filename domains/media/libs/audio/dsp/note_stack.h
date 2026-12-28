#ifndef DOMAINS_MEDIA_LIBS_AUDIO_DSP_NOTE_STACK_H
#define DOMAINS_MEDIA_LIBS_AUDIO_DSP_NOTE_STACK_H

#include <array>
#include <cstddef>
#include <cstdint>

namespace audio {

// The keys held down, for a synth that plays the newest.
class NoteStack {
 public:
  // A note already held moves to the top.
  void Press(int note);
  // Whether it was held.
  bool Release(int note);
  void Clear() { count_ = 0; }

  bool empty() const { return count_ == 0; }
  int size() const { return count_; }
  // The newest. There has to be one.
  int top() const { return notes_[static_cast<size_t>(count_ - 1)]; }

 private:
  std::array<std::uint8_t, 128> notes_{};  // Oldest first, no duplicates.
  int count_ = 0;
};

}  // namespace audio

#endif
