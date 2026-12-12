#!/bin/bash
# What .github/workflows/ios.yml runs for this app, from the repo root, with
# Xcode selected and the test simulator booted. Kept here so editing it builds
# this app only.
set -euo pipefail

(cd domains/games/apps/wordchains_ios && swift test)

# .bazelrc downloads no outputs; the IPA is read below, and a cache hit
# would otherwise leave it unmaterialized.
bazel build //domains/games/apps/wordchains_ios:WordChains \
  --remote_download_outputs=toplevel \
  --ios_minimum_os=17.0 \
  --apple_platform_type=ios

# App Store Connect rejects a bundle whose icon set isn't named in its
# Info.plist (ITMS-90713); actool writes the name under CFBundleIcons.
ipa=bazel-bin/domains/games/apps/wordchains_ios/WordChains.ipa
plist="${RUNNER_TEMP:-$(mktemp -d)}/WordChains.Info.plist"
unzip -p "$ipa" Payload/WordChains.app/Info.plist > "$plist"
plutil -p "$plist"
unzip -l "$ipa" | grep -E 'Assets\.car|AppIcon' || true
icon=$(plutil -extract CFBundleIcons.CFBundlePrimaryIcon.CFBundleIconName raw "$plist")
echo "CFBundleIcons.CFBundlePrimaryIcon.CFBundleIconName=$icon"
[ "$icon" = AppIcon ]
unzip -l "$ipa" | grep -q 'Payload/WordChains.app/Assets.car$'
# app_store_test checks the source; this checks it shipped, since an
# upload without it is rejected (ITMS-91053).
unzip -l "$ipa" | grep -q 'Payload/WordChains.app/PrivacyInfo.xcprivacy$'
# Single-player puzzles start and end on these (#1738); without them
# any graph word may, and SCOWL's license asks its notice ship too.
unzip -l "$ipa" | grep -q 'Payload/WordChains.app/common_words.txt$'
unzip -l "$ipa" | grep -q 'Payload/WordChains.app/SCOWL_COPYRIGHT$'
# A tapped chain word's definition, and WordNet's notice with it.
unzip -l "$ipa" | grep -q 'Payload/WordChains.app/definitions.json$'
unzip -l "$ipa" | grep -q 'Payload/WordChains.app/WORDNET_LICENSE$'
# iPhone only (1): an iPad family (2) asks App Review for iPad.
[ "$(plutil -extract UIDeviceFamily json -o - "$plist")" = "[1]" ]

# swift.enable_testing is needed for @testable imports because the repo
# builds -c opt, where rules_swift disables testability by default.
# Without an explicit simulator device the test runner pairs an ancient
# device type (iPhone 6s Plus) with the latest iOS runtime and the
# simulator fails to boot. The runtime is pinned too: the xcode-27
# image's iOS 27.1 and 27.2 runtimes create no iPhone 17 (simctl exits
# 147), and 27.0's does.
bazel test //domains/games/apps/wordchains_ios:WordChainsTests \
  --ios_minimum_os=17.0 \
  --features=swift.enable_testing \
  --ios_simulator_device="iPhone 17" \
  --ios_simulator_version=27.0
