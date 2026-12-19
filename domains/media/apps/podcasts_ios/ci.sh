#!/bin/bash
# What .github/workflows/ios.yml runs for this app, from the repo root, with
# Xcode selected. Kept here so editing it builds this app only.
# usage: ci.sh <simulator device> <simulator runtime>
set -euo pipefail
DEVICE=${1:?usage: ci.sh <simulator device> <simulator runtime>}
RUNTIME=${2:?usage: ci.sh <simulator device> <simulator runtime>}

(cd domains/media/apps/podcasts_ios && swift test)

# Toplevel so the IPA is materialized: .bazelrc downloads no outputs.
bazel build //domains/media/apps/podcasts_ios:Podcasts \
  --remote_download_outputs=toplevel \
  --ios_minimum_os=26.0 \
  --apple_platform_type=ios

# What app_store_test checks in the source, checked in the bundle.
ipa=bazel-bin/domains/media/apps/podcasts_ios/Podcasts.ipa
plist="${RUNNER_TEMP:-$(mktemp -d)}/Podcasts.Info.plist"
unzip -p "$ipa" Payload/TippyCasts.app/Info.plist > "$plist"
plutil -p "$plist"
[ "$(plutil -extract CFBundleName raw "$plist")" = TippyCasts ]
[ "$(plutil -extract CFBundleDisplayName raw "$plist")" = TippyCasts ]
[ "$(plutil -extract CFBundleIcons.CFBundlePrimaryIcon.CFBundleIconName raw "$plist")" = AppIcon ]
unzip -l "$ipa" | grep -q 'Payload/TippyCasts.app/Assets.car$'
unzip -l "$ipa" | grep -q 'Payload/TippyCasts.app/PrivacyInfo.xcprivacy$'
[ "$(plutil -extract UIDeviceFamily json -o - "$plist")" = "[1]" ]
[ "$(plutil -extract UIBackgroundModes json -o - "$plist")" = '["audio"]' ]

# Only the opt-in diagnostic build should ask for music library access.
if plutil -extract NSAppleMusicUsageDescription raw "$plist" >/dev/null 2>&1; then
  echo "Unexpected music library permission in the default build" >&2
  exit 1
fi

# swift.enable_testing is needed for @testable imports because the repo
# builds -c opt, where rules_swift disables testability by default.
test_flags=(
  --ios_minimum_os=26.0
  --features=swift.enable_testing
  --ios_simulator_device="$DEVICE"
  --ios_simulator_version="$RUNTIME"
)
bazel build //domains/media/apps/podcasts_ios:PodcastKitTests "${test_flags[@]}"

# Booted only once everything is built: a booted simulator saturates a
# 3-core runner for minutes, and a compile sharing the machine with it runs
# ten times slower. Shut down after, so the next app's build doesn't share
# it either. rules_apple's runner reuses this device; see boot-ios-simulator.
scripts/boot-ios-simulator "$DEVICE" "$RUNTIME"
trap 'xcrun simctl shutdown all >/dev/null 2>&1 || true' EXIT
bazel test //domains/media/apps/podcasts_ios:PodcastKitTests "${test_flags[@]}"
