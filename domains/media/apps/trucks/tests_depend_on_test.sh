#!/bin/bash
# bazel-diff reruns a test when anything it depends on changes, so the DSP that Trucks doesn't
# play must not be among what its tests depend on.
set -euo pipefail

DSP=//domains/media/libs/audio/dsp
FAILED=0

# It plays this one, so a list without it is the wrong list.
if ! grep -qx "$DSP:noise.cc" "$1"; then
  echo "noise.cc is missing: is this still what Trucks' tests depend on?"
  FAILED=1
fi

for unused in compressor equalizer limiter overdrive spectrum; do
  if grep -x "$DSP:$unused.cc" "$1"; then
    echo "Trucks doesn't use $unused, but its tests depend on it."
    FAILED=1
  fi
done

exit "$FAILED"
