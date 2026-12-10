#!/bin/bash
set -euo pipefail
export LC_ALL=C

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

for list in "$1" "$2"; do
  sort -cu "$list"
  if grep -nEv '^[a-z]{3,8}$' "$list"; then
    echo "$list must contain lowercase words of 3 to 8 letters." >&2
    exit 1
  fi
done
sort -m "$1" "$2" > "$work/excluded"
sort -cu "$work/excluded"
# ENABLE is vendored byte for byte; words leave it through the lists above.
enable_sha=$( (sha256sum "$3" 2>/dev/null || shasum -a 256 "$3") | cut -d' ' -f1)
if [ "$enable_sha" != 61ba1392a5b6199dd161fae7b483cd262fb8a88c0d49bd2c9ecb6753e755697f ]; then
  echo "$3 differs from ENABLE as published; exclude words through the lists instead." >&2
  exit 1
fi
sort -u "$3" > "$work/enable"
sort -u "$4" > "$work/common"

missing=$(comm -23 "$work/excluded" "$work/enable")
if [ -n "$missing" ]; then
  printf 'Exclusions missing from ENABLE\n%s\n' "$missing" >&2
  exit 1
fi
overlap=$(comm -12 "$work/excluded" "$work/common")
if [ -n "$overlap" ]; then
  printf 'Excluded puzzle endpoints\n%s\n' "$overlap" >&2
  exit 1
fi
