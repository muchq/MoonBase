#include "domains/media/libs/audio/dsp/reverb.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "domains/media/libs/audio/dsp/level.h"

namespace audio {
namespace {

constexpr float kSpeedOfSound = 343.0f;  // Metres a second.
constexpr float kFlat = std::numbers::sqrt2_v<float>;
constexpr float kSmoothing = 0.02f;     // Seconds to within 1%.
constexpr float kDampedOver = 2500.0f;  // Hertz.
constexpr float kLeastOfDecay = 0.1f;   // For the highs, at full damping.
constexpr float kSway = 0.0008f;        // Seconds each way, at full flutter.
// Grains of about 60 ms, which cross over in 12.
constexpr float kCross = 0.012f;
constexpr std::array<float, 4> kGrains{0.053f, 0.059f, 0.067f, 0.073f};
constexpr float kUsualTrip = 0.06f;  // Seconds round the loop, from which all grains may fly.
// Seconds for the longest wait, with room to stop ringing and for the walls to settle.
constexpr double kSettling = 0.4;
constexpr int kGainsEvery = 16;  // Samples.
// How far a wall moves in each sample. So a tail bends by a few semitones and never runs
// backwards.
constexpr double kFastest = 0.25;

// How long each line is, next to the average. In no simple ratio, or echoes would pile up.
constexpr std::array<float, 16> kWalls{0.553f, 1.427f, 0.812f, 1.169f, 0.618f, 1.523f,
                                       0.937f, 1.046f, 0.701f, 1.301f, 0.871f, 1.237f,
                                       0.659f, 1.367f, 0.753f, 1.026f};
constexpr float kFurthest = 1.523f;
// How far each scatter spreads a sound, next to the same.
constexpr std::array<float, 3> kSpreads{0.11f, 0.31f, 0.61f};
// Each scatter leaves the lines in another order.
constexpr std::array<std::array<float, 16>, 3> kPlaces{{
    {0.03f, 0.55f, 0.30f, 0.81f, 0.13f, 0.68f, 0.43f, 0.94f, 0.08f, 0.61f, 0.24f, 0.87f, 0.18f,
     0.74f, 0.37f, 0.99f},
    {0.71f, 0.02f, 0.93f, 0.27f, 0.58f, 0.15f, 0.83f, 0.39f, 0.65f, 0.09f, 0.97f, 0.33f, 0.52f,
     0.21f, 0.77f, 0.45f},
    {0.35f, 0.89f, 0.05f, 0.63f, 0.98f, 0.41f, 0.11f, 0.72f, 0.48f, 0.79f, 0.19f, 0.56f, 0.86f,
     0.29f, 0.01f, 0.67f},
}};
constexpr std::array<float, 16> kFlips{1, -1, -1, 1, 1, 1, -1, 1, -1, 1, 1, -1, -1, -1, 1, -1};
// What each side hears of the lines. Every echo is in both, and they have nothing in common. Nor
// is either one of the rotation's own patterns, which would hear a single line at a time.
constexpr std::array<float, 16> kLeft{1, 1, 1, -1, 1, 1, 1, -1, 1, 1, 1, -1, -1, -1, -1, 1};
constexpr std::array<float, 16> kRight{1, -1, 1, 1, 1, -1, 1, 1, 1, -1, 1, 1, -1, 1, -1, -1};

// A rotation, or as good as: what comes out has as much power as what goes in.
void Mix(std::array<float, 16>& frame) {
  for (size_t apart = 1; apart < 16; apart *= 2)
    for (size_t i = 0; i < 16; i += 2 * apart)
      for (size_t j = i; j < i + apart; ++j) {
        const float a = frame[j], b = frame[j + apart];
        frame[j] = a + b;
        frame[j + apart] = a - b;
      }
  for (size_t i = 0; i < 16; ++i) frame[i] *= 0.25f * kFlips[i];
}

// Between the middle two of four samples. Never louder than they are at any pitch.
float Between(float before, float from, float to, float after, float along) {
  const float a = along + 1.0f, b = along, c = along - 1.0f, d = along - 2.0f;
  return -b * c * d / 6.0f * before + a * c * d / 2.0f * from - a * b * d / 2.0f * to +
         a * b * c / 6.0f * after;
}

// How loud to play the loop, given how long it takes to go round and to fall by 60 dB. So what the
// tail of a sound adds up to is the same for any.
float Level(float trip_s, float decay_s) {
  return std::sqrt((1.0f - std::exp(-6.0f * std::numbers::ln10_v<float> * trip_s / decay_s)) /
                   2.0f);
}

// From -1 to 1 and back as `phase` does from -1 to 1. Near enough to a sine.
float Swing(float phase) { return 4.0f * phase * (1.0f - std::abs(phase)); }

}  // namespace

template <size_t kCount>
void Reverb::Lines<kCount>::Slide(double easing) {
  for (size_t i = 0; i < kCount; ++i) {
    const double away = to_[i] - back_[i];
    back_[i] =
        std::abs(away) < 0.002 ? to_[i] : back_[i] + std::clamp(easing * away, -kFastest, kFastest);
  }
}

double Reverb::Tail(const ReverbSettings& settings) {
  const float decay = std::clamp(settings.decay_s, kShortest, kLongest);
  const float size = std::clamp(settings.size_m, kSmallest, kLargest);
  // A change can turn up what is there already, from the quietest there is.
  const double louder = 20.0 * std::log10(Level(size / kSpeedOfSound, decay) /
                                          Level(kSmallest / kSpeedOfSound, kLongest));
  return kSettling + (80.0 + louder) / 60.0 * decay;
}

float Reverb::HighsLast(const ReverbSettings& settings) {
  return 1.0f - (1.0f - kLeastOfDecay) * std::clamp(settings.damping, 0.0f, 1.0f);
}

void Reverb::Prepare(float sample_rate) {
  sample_rate_ = sample_rate;
  smoothing_ = Approach(kSmoothing, 0.01f, sample_rate);
  easing_ = Approach(0.06f, 1.0f / std::numbers::e_v<float>, sample_rate);
  damping_ = 1.0f - std::exp(-2.0f * std::numbers::pi_v<float> * kDampedOver / sample_rate);
  const float trip = kLargest / kSpeedOfSound * sample_rate;
  waiting_.Prepare(static_cast<int>(kLongestPreDelay * sample_rate));
  for (size_t i = 0; i < kScatters; ++i) scatters_[i].Prepare(static_cast<int>(kSpreads[i] * trip));
  const float detour = std::ranges::max(kGrains) + kCross + kSway;
  loop_.Prepare(static_cast<int>(kFurthest * trip + detour * sample_rate));
  for (size_t i = 0; i < kLines; ++i) {
    // From 0.35 to 1.5 times a second, each at its own pace.
    const float hz = 0.35f + 1.15f * kPlaces[0][i];
    pace_[i] = 2.0f * hz / sample_rate;
  }
  Reset();
}

void Reverb::Reset() {
  waiting_.Clear();
  for (auto& scatter : scatters_) scatter.Clear();
  loop_.Clear();
  lows_ = {};
  low_cut_ = {};
  for (size_t i = 0; i < kLines; ++i) phase_[i] = 2.0f * kPlaces[1][i] - 1.0f;
  random_.seed(1);
  wings_ = {};
  until_gains_ = 0;
  fresh_ = true;
}

void Reverb::Aim(const ReverbSettings& settings) {
  const float size = std::clamp(settings.size_m, kSmallest, kLargest);
  const float trip = size / kSpeedOfSound * sample_rate_;
  const float wait = std::clamp(settings.pre_delay_s, 0.0f, kLongestPreDelay) * sample_rate_;
  for (size_t side = 0; side < 2; ++side) waiting_.Aim(side, 1.0f + wait);
  for (size_t i = 0; i < kLines; ++i) {
    loop_.Aim(i, kWalls[i] * trip);
    for (size_t s = 0; s < kScatters; ++s)
      scatters_[s].Aim(i, 1.0f + kPlaces[s][i] * kSpreads[s] * trip);
  }
}

void Reverb::SetGains(const ReverbSettings& settings) {
  // 60 dB, over the samples it takes.
  const float decay = std::clamp(settings.decay_s, kShortest, kLongest);
  const float low = -3.0f * std::numbers::ln10_v<float> / (decay * sample_rate_);
  const float high = low / HighsLast(settings);
  float trip = 0.0f;
  for (size_t i = 0; i < kLines; ++i) {
    const auto back = static_cast<float>(loop_.back(i));
    low_to_[i] = std::exp(low * back);
    high_to_[i] = std::exp(high * back);
    trip += back / kLines;
  }
  level_to_ = Level(trip / sample_rate_, decay);
  for (size_t i = 0; i < kFlying; ++i) {
    // On average a grain that flies comes from half its length further back.
    climb_[i] = std::exp(low * 0.5f * (kGrains[i] + kCross) * sample_rate_);
    chance_[i] = settings.flight * std::min(1.0f, trip / (kUsualTrip * sample_rate_));
  }
}

// Every echo becomes sixteen, spread out.
void Reverb::Diffuse(Frame& frame) {
  for (auto& scatter : scatters_) {
    scatter.Add(frame);
    for (size_t i = 0; i < kLines; ++i) frame[i] = scatter.Read(i);
    Mix(frame);
  }
}

float Reverb::Roosting(size_t line, float sway) const {
  const double far = loop_.back(line) + sway;
  const int ago = static_cast<int>(far);
  const auto along = static_cast<float>(far - ago);
  if (along == 0.0f) return loop_.At(line, ago);
  return Between(loop_.At(line, ago - 1), loop_.At(line, ago), loop_.At(line, ago + 1),
                 loop_.At(line, ago + 2), along);
}

// Read twice as fast, without the top octave, which has nowhere to go.
float Reverb::Flying(size_t line, Grain& grain) const {
  const int ago = grain.ago--;
  const auto pair = [&](int apart) {
    return loop_.At(line, ago - apart) + loop_.At(line, ago + apart);
  };
  return 0.5f * loop_.At(line, ago) + 9.0f / 32.0f * pair(1) - 1.0f / 32.0f * pair(3);
}

float Reverb::Fly(size_t line, float roosting) {
  auto& [last, now, age] = wings_[line];
  const int cross = static_cast<int>(kCross * sample_rate_);
  const int length = static_cast<int>(kGrains[line] * sample_rate_);
  if (age == 0) {
    last = now;
    const bool flies = std::uniform_real_distribution<float>(0.0f, 1.0f)(random_) < chance_[line];
    now = {flies, static_cast<int>(loop_.back(line)) + length + cross};
  }
  const float to = now.flies ? climb_[line] * Flying(line, now) : roosting;
  float out = to;
  if (age < cross && (last.flies || now.flies)) {
    const float from = last.flies ? climb_[line] * Flying(line, last) : roosting;
    out = from + static_cast<float>(age) / static_cast<float>(cross) * (to - from);
  }
  if (++age == length) age = 0;
  return out;
}

// What comes back from the walls.
Reverb::Frame Reverb::Heard(const ReverbSettings& settings) {
  const float sway = sway_.Next(settings.flutter * kSway * sample_rate_, smoothing_);
  Frame heard;
  for (size_t i = 0; i < kLines; ++i) {
    phase_[i] += pace_[i];
    if (phase_[i] >= 1.0f) phase_[i] -= 2.0f;
    heard[i] = Roosting(i, sway * Swing(phase_[i]));
  }
  for (size_t i = 0; i < kFlying; ++i) heard[i] = Fly(i, heard[i]);
  for (size_t i = 0; i < kLines; ++i) {
    low_gain_[i] += smoothing_ * (low_to_[i] - low_gain_[i]);
    high_gain_[i] += smoothing_ * (high_to_[i] - high_gain_[i]);
    lows_[i] += damping_ * (heard[i] - lows_[i]);
    heard[i] = high_gain_[i] * heard[i] + (low_gain_[i] - high_gain_[i]) * lows_[i];
  }
  Mix(heard);
  return heard;
}

void Reverb::Process(const ReverbSettings& settings, float* left, float* right, int samples) {
  Aim(settings);
  const bool cuts_low = settings.low_cut_hz > 0.0f;
  const float mix = settings.bypassed ? 0.0f : settings.mix;
  // While it fades out, it stays where it was.
  const float low_pitch =
      cuts_low || fresh_ ? Poles::Pitch(settings.low_cut_hz, sample_rate_) : low_pitch_.value();
  if (fresh_) {
    waiting_.Snap();
    loop_.Snap();
    for (auto& scatter : scatters_) scatter.Snap();
    SetGains(settings);
    low_gain_ = low_to_;
    high_gain_ = high_to_;
    level_.Snap(level_to_);
    sway_.Snap(settings.flutter * kSway * sample_rate_);
    low_pitch_.Snap(low_pitch);
    cuts_low_.Snap(cuts_low ? 1.0f : 0.0f);
    width_.Snap(settings.width);
    mix_.Snap(mix);
    fresh_ = false;
  }

  for (int n = 0; n < samples; ++n) {
    if (until_gains_-- == 0) {
      SetGains(settings);
      until_gains_ = kGainsEvery - 1;
    }
    waiting_.Slide(easing_);
    loop_.Slide(easing_);
    for (auto& scatter : scatters_) scatter.Slide(easing_);

    const std::array<float, 2> in{Clean(left[n]), Clean(right == nullptr ? left[n] : right[n])};
    waiting_.Add(in);
    const std::array<float, 2> waited{waiting_.Read(0), waiting_.Read(1)};

    Frame frame;
    for (size_t i = 0; i < kLines; ++i) frame[i] = waited[i % 2] * (0.5f / kFlat);
    Diffuse(frame);
    const Frame heard = Heard(settings);
    for (size_t i = 0; i < kLines; ++i) frame[i] += heard[i];
    loop_.Add(frame);

    std::array<float, 2> tail{};
    for (size_t i = 0; i < kLines; ++i) {
      tail[0] += kLeft[i] * frame[i];
      tail[1] += kRight[i] * frame[i];
    }
    const float level = level_.Next(level_to_, smoothing_);
    const float pitch = low_pitch_.Next(low_pitch, smoothing_);
    const float cut = cuts_low_.Next(cuts_low ? 1.0f : 0.0f, smoothing_);
    for (size_t side = 0; side < 2; ++side) {
      tail[side] *= level;
      tail[side] += cut * (low_cut_[side].Next(tail[side], pitch, kFlat).high - tail[side]);
    }
    const float middle = (tail[0] + tail[1]) / 2.0f;
    const float width = width_.Next(settings.width, smoothing_);
    const float wet = mix_.Next(mix, smoothing_);
    left[n] = (1.0f - wet) * in[0] + wet * (middle + width * (tail[0] - middle));
    if (right != nullptr)
      right[n] = (1.0f - wet) * in[1] + wet * (middle + width * (tail[1] - middle));
  }
}

}  // namespace audio
