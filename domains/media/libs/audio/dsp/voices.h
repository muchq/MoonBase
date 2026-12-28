#ifndef DOMAINS_MEDIA_LIBS_AUDIO_DSP_VOICES_H
#define DOMAINS_MEDIA_LIBS_AUDIO_DSP_VOICES_H

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <tuple>

namespace audio {

// Shares a few voices out among the notes struck. A `Voice` has these:
//   void Start(int note, float velocity, float from, float place);
//   void Release();
//   void Silence();
//   int note() const;
//   bool held() const;  // Its key is down.
//   bool idle() const;  // It makes no sound.
// `from` is the last note struck, to glide from. `place` is where full spread puts it,
// from -1 on the left to 1.
template <typename Voice, size_t kCount>
class Voices {
 public:
  // With every voice busy it takes over the one released longest ago, or else the
  // one held longest.
  void NoteOn(int note, float velocity) { Start(SlotFor(note), note, velocity); }

  // As if from silence, whatever that voice was playing. This also needs
  //   void Drop();  // Makes it idle, but fades what it played under its next.
  void Retrigger(int note, float velocity) {
    Slot& slot = SlotFor(note);
    if (!slot.voice.idle()) slot.voice.Drop();
    Start(slot, note, velocity);
  }

  // For a synth with one note at a time. These also need Drop and
  //   void Move(int note);  // To the middle, and slides there from where it is.
  //   void Cut();           // Releases it, to be gone within moments.
  //   float pitch() const;  // With what is left of a slide.
  //
  // Cuts whatever sounds, and starts an idle voice, so that every strike is the same.
  void Solo(int note, float velocity, bool glides) {
    const Voice& last = newest();
    const float from = !glides || last_ < 0 ? static_cast<float>(note)
                       : last.idle()        ? static_cast<float>(last_)
                                            : last.pitch();
    Each([](Voice& voice) { voice.Cut(); });
    const auto order = [](const Slot& slot) { return slot.voice.idle() ? 0 : slot.since; };
    Slot& slot = *std::ranges::min_element(slots_, {}, order);
    if (!slot.voice.idle()) slot.voice.Drop();
    slot.place = 0;
    slot.voice.Start(note, velocity, from, kPlaces[slot.place]);
    slot.since = ++events_;
    last_ = note;
    newest_ = static_cast<size_t>(&slot - slots_.data());
  }
  void Move(int note) {
    slots_[newest_].voice.Move(note);
    last_ = note;
  }
  // Releases every other, and makes it the newest.
  void Keep(int note) {
    bool kept = false;
    for (size_t i = 0; i < kCount; ++i) {
      Slot& slot = slots_[i];
      if (!slot.voice.held()) continue;
      if (!kept && slot.voice.note() == note) {
        kept = true;
        newest_ = i;
        slot.place = 0;
        Move(note);
      } else {
        slot.voice.Release();
        slot.since = ++events_;
      }
    }
  }

  void NoteOff(int note) {
    for (Slot& slot : slots_) {
      if (!slot.voice.held() || slot.voice.note() != note) continue;
      slot.voice.Release();
      slot.since = ++events_;
    }
  }

  void ReleaseAll() {
    ++events_;
    for (Slot& slot : slots_) {
      if (!slot.voice.held()) continue;
      slot.voice.Release();
      slot.since = events_;
    }
  }

  void Silence() {
    for (Slot& slot : slots_) slot.voice.Silence();
    last_ = -1;
  }

  // Every voice that sounds.
  void Each(auto&& visit) {
    for (Slot& slot : slots_)
      if (!slot.voice.idle()) visit(slot.voice);
  }

  // A bit for each of them.
  std::uint32_t sounding() const {
    std::uint32_t bits = 0;
    for (size_t i = 0; i < kCount; ++i)
      if (!slots_[i].voice.idle()) bits |= 1u << i;
    return bits;
  }

  // The last one started.
  const Voice& newest() const { return slots_[newest_].voice; }

 private:
  // Each note takes the first place that no held note has. So a melody stays in the
  // middle, whatever still rings, and a chord fans out.
  static constexpr std::array<float, 8> kPlaces{0.0f, -0.5f,  0.5f,  -1.0f,
                                                1.0f, -0.75f, 0.75f, -0.25f};
  static_assert(kCount <= kPlaces.size());

  struct Slot {
    Voice voice;
    std::uint64_t since = 0;  // Counts strikes and releases, to tell which came first.
    size_t place = 0;         // In kPlaces.
  };

  Slot& SlotFor(int note) {
    // Its own voice first, then a free one, a released one, and a held one.
    const auto order = [&](const Slot& slot) {
      const Voice& voice = slot.voice;
      const int rank = voice.idle() ? 1 : voice.note() == note ? 0 : voice.held() ? 3 : 2;
      return std::tuple(rank, rank == 1 ? 0 : slot.since);
    };
    return *std::ranges::min_element(slots_, {}, order);
  }

  void Start(Slot& slot, int note, float velocity) {
    std::array<bool, kCount> taken{};
    for (const Slot& other : slots_)
      if (&other != &slot && other.voice.held()) taken[other.place] = true;
    slot.place = static_cast<size_t>(std::ranges::find(taken, false) - taken.begin());
    slot.voice.Start(note, velocity, static_cast<float>(last_ < 0 ? note : last_),
                     kPlaces[slot.place]);
    slot.since = ++events_;
    last_ = note;
    newest_ = static_cast<size_t>(&slot - slots_.data());
  }

  std::array<Slot, kCount> slots_;
  std::uint64_t events_ = 0;
  int last_ = -1;
  size_t newest_ = 0;
};

}  // namespace audio

#endif
