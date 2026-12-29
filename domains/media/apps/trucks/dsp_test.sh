#!/bin/bash
# A change to a DSP part reruns the tests of every plug-in built from it, so Trucks is built
# from no more of them than these. The shared UI and parameters bring in copies.
set -euo pipefail

diff <(sed -n 's|^//domains/media/libs/audio/dsp:\(.*\)\.h$|\1|p' "$1" | LC_ALL=C sort) - <<'PARTS'
copies
distortion
filter
lfo
noise
oscillator
poles
smoothing
song
stereo
voices
PARTS
