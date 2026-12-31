#!/bin/bash
# What App Store Connect validates in the bundle's inputs, checked on Linux so a
# regression shows up on every PR instead of at the first signed upload.
set -uo pipefail

PKG=domains/media/apps/podcasts_ios
PLIST=$PKG/Info.plist
ICON=$PKG/Sources/AppIcon.icon

FAILURES=0
pass() { echo "  ok    $1"; }
fail() {
  echo "  FAIL  $1"
  FAILURES=$((FAILURES + 1))
}
check() {
  local desc=$1
  shift
  if "$@"; then pass "$desc"; else fail "$desc"; fi
}

# The lines following <key>$1</key> up to the next <key>, whitespace stripped.
value_of() {
  awk -v key="<key>$1</key>" '
    { line = $0; gsub(/^[ \t]+|[ \t]+$/, "", line) }
    found && line ~ /^<key>/ { exit }
    found && line != "" { print line }
    line == key { found = 1 }
  ' "$PLIST" | tr -d '\n'
}

# Big-endian unsigned int of $2 bytes at offset $1 in file $3.
be_uint() { od -An -tu1 -j "$1" -N "$2" "$3" | awk '{ for (i = 1; i <= NF; i++) n = n * 256 + $i } END { print n }'; }
is_png() { [ "$(od -An -tx1 -N 8 "$1" | tr -d ' \n')" = 89504e470d0a1a0a ]; }
# Chunk types before the image data. tRNS there makes an RGB image transparent.
chunks_before_idat() {
  local offset=8 size len type
  size=$(wc -c <"$1")
  while [ "$offset" -lt "$size" ]; do
    len=$(be_uint "$offset" 4 "$1")
    type=$(od -An -c -j $((offset + 4)) -N 4 "$1" | tr -d ' \n')
    [ "$type" = IDAT ] && return
    echo "$type"
    offset=$((offset + 12 + len))
  done
}
build_has() { tr -d ' \n' <"$PKG/BUILD.bazel" | grep -qF "$1"; }

echo "podcasts_ios app store"

command -v jq >/dev/null || fail "jq is installed (reads icon.json)"

# App Store Connect refuses an Apple app's name (ITMS-90129); "Podcasts" is.
# CFBundleName is PRODUCT_NAME, which rules_apple takes from bundle_name.
check "display name is TippyCasts" test "$(value_of CFBundleDisplayName)" = "<string>TippyCasts</string>"
check "CFBundleName comes from bundle_name" test "$(value_of CFBundleName)" = '<string>$(PRODUCT_NAME)</string>'
check "bundle name is TippyCasts" build_has 'bundle_name="TippyCasts"'

# The release builds arm64 only; a capability the binary lacks fails validation.
check "requires arm64, not armv7" \
  test "$(value_of UIRequiredDeviceCapabilities)" = "<array><string>arm64</string></array>"
# Without it every TestFlight build stops at an export-compliance question.
check "declares no non-exempt encryption" \
  test "$(value_of ITSAppUsesNonExemptEncryption)" = "<false/>"
# Without it iOS suspends the app, and the episode, when the screen locks.
check "plays audio in the background" \
  test "$(value_of UIBackgroundModes)" = "<array><string>audio</string></array>"

# iOS 26 takes an Icon Composer .icon bundle; rules_apple refuses a legacy
# .appiconset at this minimum OS. The bundle is named for the app's
# CFBundleIconName, which test-ios checks in the IPA.
check "no legacy .appiconset" bash -c '[ -z "$(find "$1" -name "*.appiconset")" ]' _ "$PKG/Sources"
check "BUILD passes the .icon bundle as app_icons" build_has 'app_icons=glob(["Sources/AppIcon.icon/**"])'
check "icon.json parses" bash -c 'jq -e . "$1" >/dev/null 2>&1' _ "$ICON/icon.json"
check "icon.json sets a background fill" bash -c 'jq -e .fill "$1" >/dev/null 2>&1' _ "$ICON/icon.json"
layers=$(jq -r '.groups[].layers[]."image-name"' "$ICON/icon.json" 2>/dev/null)
check "icon.json names at least one layer image" test -n "$layers"
for layer in $layers; do
  image=$ICON/Assets/$layer
  if [ -f "$image" ] && is_png "$image"; then
    pass "layer $layer is a PNG"
    check "layer $layer is 1024 wide" test "$(be_uint 16 4 "$image")" = 1024
    check "layer $layer is 1024 tall" test "$(be_uint 20 4 "$image")" = 1024
    # The icon is a full-bleed photo: an opaque layer, colour type 2 (RGB).
    check "layer $layer has no alpha channel" test "$(be_uint 25 1 "$image")" = 2
    check "layer $layer has no tRNS transparency" bash -c '! grep -qx tRNS <<<"$1"' _ "$(chunks_before_idat "$image")"
  else
    fail "layer $layer is a PNG in Assets/"
  fi
done

# iPhone only: an iPad build needs iPad screenshots, review and layout.
check "the app targets iPhone only" \
  bash -c 'tr -d " \n" <"$1" | grep -qE "families=\[\"iphone\",?\]"' _ "$PKG/BUILD.bazel"
check "the plist names no iPad orientations" bash -c '! grep -q "~ipad" "$1"' _ "$PLIST"

# The release workflow signs with --define=ios_release_signing=true and
# decodes the profile into this package; nothing else connects the two.
check "release signing is the flag the release passes" \
  build_has 'define_values={"ios_release_signing":"true"}'
check "release signing selects the decoded profile" \
  build_has '":release_signing":":provisioning_profile"'

# Apple rejects an upload (ITMS-91053) whose code calls a required-reason
# API its privacy manifest doesn't declare.
MANIFEST=$PKG/Sources/Resources/PrivacyInfo.xcprivacy
check "a privacy manifest ships in the bundle's resources" test -f "$MANIFEST"
# -R: runfiles are symlinks, which -r skips.
# declares CATEGORY REASON: the manifest lists the category with that reason.
declares() {
  tr -d " \t\n" <"$MANIFEST" |
    grep -q "<string>NSPrivacyAccessedAPICategory$1</string><key>NSPrivacyAccessedAPITypeReasons</key><array><string>$2</string></array>"
}
if grep -Rqw UserDefaults "$PKG/Sources"; then
  check "the manifest declares UserDefaults, for this app's own use (CA92.1)" declares UserDefaults CA92.1
fi
# FileManager's attributes carry timestamps whichever key is read.
if grep -RqE 'attributesOfItem|creationDate|modificationDate|\bstat\(' "$PKG/Sources"; then
  check "the manifest declares file timestamps, for files in the app container (C617.1)" declares FileTimestamp C617.1
fi

# About's newest release is the version being shipped: a bump without its
# notes, or notes under a version that never ships, fails here.
CHANGELOG=$PKG/Sources/PodcastKit/Changelog.swift
newest=$(grep -m1 -oE 'Release\(version: "[^"]+"' "$CHANGELOG" | sed -E 's/.*"(.*)"/\1/')
check "the newest changelog entry ($newest) is the plist version" \
  test "$(value_of CFBundleShortVersionString)" = "<string>$newest</string>"

# UI tests can't read where a link goes, and AppStoreTests only pins the URL.
ABOUT=$PKG/Sources/App/Views/SettingsViews.swift
for link in 'Link(destination: AppStore.page)' 'ShareLink(item: AppStore.page)'; do
  check "About has $link" grep -qF " $link {" "$ABOUT"
done

# A reload that redraws the screen around an open menu can drop a press on it,
# about one time in six: too rare for the UI test to catch on one run.
APP=$PKG/Sources/App
# reads_reload VIEW FILE: the view's own source reads what a reload changes.
reads_reload() {
  local body
  body=$(sed -n "/^struct $1: View {/,/^}/p" "$2")
  [ -z "$body" ] || grep -qwE 'model\.(shelf|podcasts|folders|isRefreshing|revision)' <<<"$body"
}
not() { ! "$@"; }
check "a reload doesn't redraw the library's menu" not reads_reload LibraryView "$APP/Views/LibraryView.swift"
check "a reload doesn't redraw the tab bar" not reads_reload AppTabs "$APP/Views/AppTabs.swift"
check "settings don't follow the library's revision" not grep -q '_ = revision' "$APP/AppModel.swift"

# LazySoundOutputTests covers the wrapper; this, that the app uses it. Audio
# made at launch kills the app if iOS's audio service doesn't answer.
bare=$(grep -rnE 'AVSoundOutput\(\)' "$APP" | grep -cvE 'LazySoundOutput \{ AVSoundOutput\(\) \}')
check "no audio is made at launch" test "$bare" -eq 0

if [ "$FAILURES" -ne 0 ]; then
  echo "$FAILURES failure(s)"
  exit 1
fi
