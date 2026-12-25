#!/bin/bash
# public/play ships copies, since the Worker serves public/ without a build.
# Each must match its source: words.txt the race dictionary, the puzzle
# words and their SCOWL notice, and the definitions and their WordNet
# license, the files the iOS app bundles.
set -euo pipefail
status=0
while [ $# -gt 0 ]; do
  if ! cmp -s "$1" "$2"; then
    echo "$2 differs from $1; copy the source over it (bazel build it first if generated)." >&2
    diff "$1" "$2" | head -20 >&2 || true
    status=1
  fi
  shift 2
done
exit $status
