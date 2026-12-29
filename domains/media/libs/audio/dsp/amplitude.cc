#include "domains/media/libs/audio/dsp/amplitude.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace audio {
namespace {

// Where each stage turns the sound by a quarter of a cycle, taking the two rows in turn.
// These are the roots of an elliptic design, which keep the rows within 0.1 degrees of a
// quarter of a cycle apart between 15 Hz and 100 kHz. The filters squeeze everything above
// that in under half the sample rate, which puts 20 kHz at 96 kHz when the rate is 44.1.
constexpr float kTurnsHz[] = {4.8583f,     16.6134f,    35.3396f,    68.8945f,
                              131.3579f,   248.9402f,   470.9810f,   890.6600f,
                              1684.1444f,  3184.8419f,  6025.5436f,  11419.1822f,
                              21772.4318f, 42445.3335f, 90288.6378f, 308751.566f};

}  // namespace

void Amplitude::Prepare(float sample_rate) {
  for (size_t stage = 0; stage < kStages; ++stage)
    for (size_t row = 0; row < 4; ++row) {
      const float turn = std::numbers::pi_v<float> * kTurnsHz[2 * stage + row % 2] / sample_rate;
      turns_[stage][row] = (turn - 1.0f) / (turn + 1.0f);
    }
  Reset();
}

float Amplitude::Next(float left, float right) {
  Rows now{left, left, right, right};
  for (size_t stage = 0; stage < kStages; ++stage) {
    Rows out;
    for (size_t row = 0; row < 4; ++row)
      out[row] = turns_[stage][row] * (now[row] - past_[stage + 1][row]) + past_[stage][row];
    past_[stage] = now;
    now = out;
  }
  past_[kStages] = now;
  const float square =
      std::max(now[0] * now[0] + now[1] * now[1], now[2] * now[2] + now[3] * now[3]);
  return std::max({std::sqrt(square), std::abs(left), std::abs(right)});
}

}  // namespace audio
