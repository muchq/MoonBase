#include "domains/media/apps/multienvelope/bank.h"

#include <cmath>

namespace multienvelope {
namespace {

const Patch kNoPatch;
const Shapes kNoShapes;

// A host's count of the song and ours differ by less than this unless it has jumped.
constexpr double kSameTime = 0.01;  // Quarter notes.

}  // namespace

Bank::Bank() : patch_(&kNoPatch), shapes_(&kNoShapes), lfos_{Lfo(0), Lfo(1), Lfo(2), Lfo(3)} {
  Reset();
}

void Bank::Prepare(float sample_rate) {
  sample_rate_ = sample_rate;
  smoothing_ = audio::Approach(0.02f, 0.01f, sample_rate);
  Reset();
}

void Bank::Reset() {
  keys_.reset();
  for (auto& envelope : envelopes_) envelope.Reset();
  // Still in time, wherever in a block this is.
  song_.position = expected_;
  for (size_t i = 0; i < kLfos; ++i) {
    lfos_[i] = Lfo(static_cast<int>(i));
    lfos_[i].Follow(song_, patch_->lfos[i].sync, patch_->lfos[i].run);
  }
  expected_.reset();
  settled_ = false;
}

void Bank::StartBlock(const Patch& patch, const Shapes& shapes, const audio::Song& song) {
  patch_ = &patch;
  shapes_ = &shapes;
  for (size_t i = 0; i < kEnvelopes; ++i) {
    const auto& settings = patch.envelopes[i];
    timed_[i] = settings.custom ? Timed{shapes[i], settings.length_s} : ShapeOf(settings.adsr);
  }
  const bool jumped =
      song.position && !(expected_ && std::abs(*song.position - *expected_) < kSameTime);
  expected_ = song.position;
  song_ = song;
  quarters_a_sample_ = song.bpm / 60.0 / sample_rate_;
  for (size_t i = 0; i < kLfos; ++i) {
    const auto& settings = patch.lfos[i];
    lfos_[i].Follow(song, settings.sync, settings.run);
    if (jumped && settings.sync != 0 && settings.run == audio::LfoRun::kFree) lfos_[i].Rewind();
  }
  if (settled_) return;
  settled_ = true;
  for (size_t i = 0; i < kEnvelopes; ++i) amounts_[i].Snap(patch.envelopes[i].amount);
  for (size_t i = 0; i < kLfos; ++i) amounts_[kEnvelopes + i].Snap(patch.lfos[i].amount);
}

void Bank::NoteOn(int note) {
  const bool first = keys_.none();
  keys_.set(static_cast<size_t>(note) % keys_.size());
  for (size_t i = 0; i < kEnvelopes; ++i)
    if (first || patch_->envelopes[i].every_note) envelopes_[i].Strike(timed_[i], sample_rate_);
  for (size_t i = 0; i < kLfos; ++i)
    if (patch_->lfos[i].run != audio::LfoRun::kFree) lfos_[i].Restart();
}

void Bank::NoteOff(int note) {
  const auto key = static_cast<size_t>(note) % keys_.size();
  if (!keys_[key]) return;
  keys_.reset(key);
  if (keys_.none()) ReleaseEnvelopes();
}

void Bank::ReleaseAll() {
  keys_.reset();
  ReleaseEnvelopes();
}

void Bank::ReleaseEnvelopes() {
  for (size_t i = 0; i < kEnvelopes; ++i) envelopes_[i].Release(timed_[i], sample_rate_);
}

Levels Bank::Rest() const {
  Levels rest{};
  for (size_t i = 0; i < kEnvelopes; ++i) {
    const auto& settings = patch_->envelopes[i];
    const Shape& shape = timed_[i].shape;
    const float level = settings.amount * shape[shape.size() - 1].y;
    rest[i] = settings.upside_down ? 1.0f - level : level;
  }
  return rest;
}

const Levels& Bank::Next() {
  for (size_t i = 0; i < kEnvelopes; ++i) {
    const auto& settings = patch_->envelopes[i];
    const float level =
        amounts_[i].Next(settings.amount, smoothing_) * envelopes_[i].Next(timed_[i], sample_rate_);
    levels_[i] = settings.upside_down ? 1.0f - level : level;
  }
  for (size_t i = 0; i < kLfos; ++i) {
    const auto& settings = patch_->lfos[i];
    const size_t out = kEnvelopes + i;
    const float swing = lfos_[i].Next(settings.wave, (*shapes_)[out], settings.hz, sample_rate_,
                                      smoothing_, settings.run);
    levels_[out] = amounts_[out].Next(settings.amount, smoothing_) *
                   (settings.one_way ? 0.5f * (swing + 1.0f) : swing);
  }
  if (expected_) *expected_ += quarters_a_sample_;
  return levels_;
}

}  // namespace multienvelope
