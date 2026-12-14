#!/bin/bash
# definitions.json gives a word its everyday sense where WordNet's is wrong.
set -euo pipefail

defs=$1
for row in \
  '"max":["noun","the largest possible quantity"]' \
  '"maxes":["noun","the largest possible quantity","max"]' \
  '"bunny":["noun","a rabbit, especially a young one"]' \
  '"hood":["noun","a covering for the head and neck, often part of a coat"]' \
  '"hoods":["noun","a covering for the head and neck, often part of a coat","hood"]'; do
  if ! grep -qF "$row" "$defs"; then
    echo "definitions.json lacks $row" >&2
    exit 1
  fi
done
