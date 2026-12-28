// How long the engine takes, in nanoseconds a sample and as a share of one core. Not a test,
// as it depends on the machine.

#include <algorithm>
#include <chrono>
#include <cstdio>

#include "domains/media/apps/trucks/synth.h"

#ifdef __SSE__
#include <xmmintrin.h>
#endif

namespace trucks {
namespace {

void Time(const char* name, const Patch& patch, int hits, float sample_rate) {
  using Clock = std::chrono::steady_clock;
  const int samples = static_cast<int>(sample_rate);
  double best = 1e9;
  float most = 0.0f;  // Printed, so that none of it is optimised away.
  for (int run = 0; run < 3; ++run) {
    Synth synth;
    synth.Prepare(sample_rate);
    for (int i = 0; i < hits; ++i) synth.NoteOn(40 + i, 1.0f);
    const auto start = Clock::now();
    for (int i = 0; i < samples; ++i) most = std::max(most, synth.Next(patch).left);
    best = std::min(best, std::chrono::duration<double>(Clock::now() - start).count());
  }
  std::printf("%-22s %6.0f ns %5.1f%% (peak %.2f)\n", name,
              1e9 * best / static_cast<double>(samples), 100.0 * best, static_cast<double>(most));
}

// Everything at once, for as long as it is timed.
Patch Everything() {
  Patch patch;
  patch.levels = {0.7f, 0.7f, 0.7f};
  for (Contour& contour : patch.contours) contour = {.hold_s = 2.0f, .decay_s = 10.0f};
  patch.spare = patch.contours[0];
  patch.shell_mix = patch.width = 1.0f;
  patch.ring_s = 5.0f;
  patch.drive_db = 24.0f;
  patch.by_lfo.shell_octaves = 0.2f;
  patch.by_envelope.noise_cutoff_octaves = 1.0f;
  return patch;
}

}  // namespace
}  // namespace trucks

int main() {
  using namespace trucks;
#ifdef __SSE__
  _mm_setcsr(_mm_getcsr() | 0x8040);  // No denormals, as in the plug-in.
#endif
  const Patch everything = Everything();
  Time("8 hits, everything", everything, 8, 48000.0f);
  Time("the same at 96 kHz", everything, 8, 96000.0f);
  Time("1 hit, everything", everything, 1, 48000.0f);
  Patch tails = everything;
  for (Contour& contour : tails.contours) contour = {.decay_s = 0.002f};
  tails.ring_s = 10.0f;
  Time("8 shells ringing", tails, 8, 48000.0f);
  Time("1 hit, Init", {}, 1, 48000.0f);
}
