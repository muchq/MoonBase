#!/bin/bash
# The app plays only race-length words, so its graph holds exactly those:
# every node a race word, every race word a node. Launch decodes it whole.
set -euo pipefail

graph=$1 words=$2
if ! diff <(jq -r '.nodes[]' "$graph" | LC_ALL=C sort) <(LC_ALL=C sort "$words") > /dev/null; then
  echo "word_graph.json nodes differ from the race words:" \
    "$(jq '.nodes | length' "$graph") nodes, $(wc -l < "$words" | tr -d ' ') race words" >&2
  exit 1
fi
