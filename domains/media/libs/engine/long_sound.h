#ifndef DOMAINS_MEDIA_LIBS_ENGINE_LONG_SOUND_H
#define DOMAINS_MEDIA_LIBS_ENGINE_LONG_SOUND_H

#include <juce_audio_basics/juce_audio_basics.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <set>
#include <vector>

namespace engine {

// A sound that is too long to hold all of it. It is in pieces, and only those that will soon be
// heard are in memory. One thread reads and lets go of them while others play them, and nobody
// waits for anybody.
class LongSound {
 public:
  static constexpr int kPiece = 1 << 14;  // In samples. The last can be shorter.

  // Fills `to` with what there is from `first` on, or says that it can't.
  using Fill = std::function<bool(std::int64_t first, juce::AudioBuffer<float>& to)>;
  LongSound(std::int64_t samples, int channels, Fill fill);
  ~LongSound();

  std::int64_t samples() const { return samples_; }
  std::int64_t pieces() const { return static_cast<std::int64_t>(pieces_.size()); }

  // For the thread that reads.

  bool Has(std::int64_t piece) const { return At(piece).load() != nullptr; }
  // Silence if it can't be read.
  void Read(std::int64_t piece);
  // Lets go of all others.
  void Keep(const std::set<std::int64_t>& pieces);

  // For those that play. What Get returns is there for as long as any of these is.
  class Use {
   public:
    explicit Use(const LongSound* sound) : sound_(sound) {
      if (sound_) ++sound_->users_;
    }
    ~Use() {
      if (sound_) --sound_->users_;
    }
    Use(const Use&) = delete;
    Use& operator=(const Use&) = delete;

   private:
    const LongSound* const sound_;
  };
  // Null if it isn't in memory.
  const juce::AudioBuffer<float>* Get(std::int64_t piece) const { return At(piece).load(); }

 private:
  using Piece = std::atomic<const juce::AudioBuffer<float>*>;
  const Piece& At(std::int64_t piece) const { return pieces_[static_cast<size_t>(piece)]; }
  Piece& At(std::int64_t piece) { return pieces_[static_cast<size_t>(piece)]; }

  const std::int64_t samples_;
  const int channels_;
  const Fill fill_;
  std::vector<Piece> pieces_;
  std::set<std::int64_t> here_;  // Those that aren't null.
  // No longer in `pieces_`, but somebody may have got one before that.
  std::vector<std::unique_ptr<const juce::AudioBuffer<float>>> old_;
  mutable std::atomic<int> users_ = 0;
};

}  // namespace engine

#endif
