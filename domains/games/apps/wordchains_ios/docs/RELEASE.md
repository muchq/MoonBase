# Word Chains iOS — Release & App Store Publishing

## Overview

The iOS release pipeline mirrors the wordchains CLI release process:

1. **Version detection** — after each green `main` build, CI reads
   `CFBundleShortVersionString` from `Info.plist` and releases it if no
   `wordchains-ios-v<VERSION>` tag exists
2. **Tagging** — creates that tag; the tag is the record that the version shipped
3. **Build** — Bazel builds the iOS app on macOS runners (`rules_apple` + `rules_swift`).
   With the code-signing secrets configured, this is a signed **device (arm64)** build;
   without them it falls back to an unsigned simulator build (not App Store uploadable)
4. **Release** — creates a GitHub Release with the Bazel-produced IPA artifact
5. **App Store upload** — pushes the IPA to App Store Connect (TestFlight) via
   `fastlane pilot` using the App Store Connect API key (skipped with a warning
   until the secrets are configured)

### Multiplayer rollout for 1.0.3

Deploy the updated [games hub](../../../apis/games_hub/README.md) before
distributing 1.0.3 through TestFlight or the App Store. Race Friends creates
its two-player table with the hub's new `createInviteRace` command.

Use a hub build that understands `firstFinishWins` for a rollback after
heads-up races have run. Older builds fail to load the table when the stored
result shows the first player finished over par while the other player was
still racing. If a compatible rollback build is unavailable, roll forward
with a hub fix.

## Testing Before Publication

### Run unit tests (fastest)

A `Package.swift` is provided for running tests locally via Swift Package Manager.
This exercises the WordGraph BFS algorithms, `isOneLetterAway` validation, and
graph query helpers, and the race client's wire codec, state and text
(`Sources/Hub`) — the same logic paths used in the iOS app.

```sh
cd domains/games/apps/wordchains_ios
swift test
```


### Run in the iOS Simulator (Xcode)

To test the full app UI on a simulator:

```sh
cd domains/games/apps/wordchains_ios
open Package.swift
```

In Xcode:
1. Select the **WordChains** scheme
2. Choose an iPhone simulator (e.g. iPhone 17, iOS 27)
3. Press **Cmd+R** to build and run

> **Note:** The app loads `word_graph.json` from the bundle at startup. When
> running via SPM in Xcode, the graph won't be bundled automatically. For
> full-app testing with the real graph, use the Bazel build (see below) or
> manually copy the generated graph into the simulator's app container.

### Build with Bazel

The canonical build uses Bazel (the repo's pinned version, currently 9.x —
`rules_apple` 4.5+ supports Bazel 9). These are the same commands the
`test-ios` CI job runs:

```sh
# Build the iOS app (simulator):
bazel build //domains/games/apps/wordchains_ios:WordChains \
  --ios_minimum_os=17.0 \
  --apple_platform_type=ios

# Run the Bazel-based unit tests:
# (swift.enable_testing is needed for @testable imports because the repo
# defaults to -c opt; the explicit simulator device avoids the runner
# pairing an ancient device type with the newest iOS runtime.)
bazel test //domains/games/apps/wordchains_ios:WordChainsTests \
  //domains/games/apps/wordchains_ios:WordChainsUITests \
  --ios_minimum_os=17.0 \
  --features=swift.enable_testing \
  --ios_simulator_device="iPhone 17" \
  --ios_simulator_version=27.0
```

> **Simulator runtime:** The build requires an iOS simulator runtime matching
> your Xcode SDK version. If you see "No simulator runtime version available",
> install the matching runtime: **Xcode > Settings > Platforms > + (iOS)**.

`WordChainsUITests` covers only what needs a simulator: the keyboard staying up on Return, submitted words clearing in solo play and races, error layout over the keyboard, 44pt tap targets, and a results word opening its definition popover (WordNet's gloss for COAL in a race result shows `definitions.json` shipped). Input logic (Return submits, stale errors clear, hints, Undo) is in `WordEntryTests`, which `swift test` runs. Set `--ios_simulator_version` to an installed runtime for local runs.
Simulator tests cannot validate physical haptic feel; check that on an iPhone.
The iOS UI tests workflow runs separately from `test-ios`. On PRs and pushes
to main, `scripts/ios-ui-needed` checks for changes to the app, its word list,
and shared build inputs.

### Manual testing checklist

Before submitting to the App Store, verify these scenarios:

- [ ] **Quick Play** — launch the app and tap Play. The puzzle slides in before the keyboard opens. Type valid words and reach the target word. Return submits each word once.
- [ ] **Undo** — removes the last move and clears the field/error; disabled at the start and unavailable after completion
- [ ] **Daily Challenge** — solve today's puzzle and relaunch. The menu marks that difficulty as Solved and offers View Result. The saved chain and score are visible. Share Result shows the move count, score, and a tile grid that highlights each changed position while hiding the letters. Another difficulty or day has its own puzzle.
- [ ] **Time Attack** — the bar above the input counts down from 120 seconds (3 letters), 150 (4), or 210 (5); a solve shows "Solved!" and the next puzzle follows with the keyboard still up; at 0 moves stop and one summary shows solved, points and best; "Beat your best" starts a fresh sprint. Backgrounded past the deadline, returning shows the summary. VoiceOver reads the bar and announces each solve and the summary; with Reduce Motion on, nothing scales. On a compact iPhone the input row never moves.
- [ ] **Input validation** — wrong length, not in dictionary, not one-letter-away, already used
- [ ] **Definitions** — tap a word in a finished chain (Quick Play results, Time Attack summary, a race result): a small popover gives its WordNet definition, or a quip for a word WordNet lacks; tapping outside closes it.
- [ ] **Hint system** — in Quick Play the lightbulb fills the next word without submitting and at a dead end asks the player to undo. Daily Challenge and Time Attack hide the lightbulb.
- [ ] **Skip** — in Time Attack only, the orange skip button deals the next puzzle with the keyboard still up and costs 50 points every time, below zero too; the banner says how many of the sprint's two skips are left, and the button is disabled once both are spent or while a solve is celebrated. VoiceOver announces every skip, including back-to-back ones.
- [ ] **Scoring** — optimal solve gives 150 pts (100 base + 50 bonus), extra steps reduce score
- [ ] **Solo stats** — solve puzzles in two modes, quit, and relaunch. Solved, Optimal, Best Streak, and Score stay in the menu. The next solve starts a new session streak.
- [ ] **Free Undo** — in every solo mode, explore a detour, undo it, then finish optimally: the final chain still earns 150 points. Undo intentionally carries no score penalty and encourages experimentation.
- [ ] **Difficulty levels** — Easy (3 letters), Medium (4), Hard (5)
- [ ] **Accessibility** — VoiceOver reads each error; with Reduce Motion on, the field does not shake
- [ ] **Settings** — turn off Haptics and turn on Reduce Motion from the menu, then relaunch. On an iPhone, verify that incorrect words, solves, and the sprint summary produce no haptics. The field and celebrations stay still. With device Reduce Motion enabled, the app shows Reduce Motion as on.
- [ ] **Dark mode** — colors remain readable in dark appearance
- [ ] **Quick race — seek** — choose Any/3/4/5 letters, start looking, verify the waiting ladder and 90-second ring/countdown, then tap Back and confirm matchmaking ends
- [ ] **Quick race — expiry** — let the seek expire, verify “Nobody came. Keep looking?”, retry with Keep looking, and exit with Back
- [ ] **Quick race — match** — match a second player, verify the opponent announcement and 3–2–1 countdown lead into the race. Check VoiceOver and Reduce Motion. On iPhone, feel a light tick at each count and distinct feedback for the winner, the other player, and a timeout. Repeat with Haptics off and verify the phone stays quiet.
- [ ] **Race friends** — create a room, copy the invite code, and join with that
  code on a second device. Both players see the countdown. The first to reach
  the target ends the race for both, and the results say how it ended, the rule,
  and each player's time and steps. Either player can choose Next race; the other
  picks Accept or Not now, and the race starts only once both agree.
  A refused word shows the hub's reason, and backgrounding and returning keeps the seat.
- [ ] **Update to race** — checked by the UI tests with `-raceOutdatedUITest`: when the
  hub's minimum version is above the app's, Race friends offers only the App Store.
- [ ] **Race Friends on the web** — open [the web lobby](https://muchq.com/games),
  enter the code from the iOS host, and join its race. Both clients start after
  the countdown and show the first finisher's result.
- [ ] **Leaving races** — Back asks for confirmation in an active race. Verify that
  leaving returns to the menu and releases the seat. To switch friend rooms, return
  to the menu, open Race friends, and enter the new code.

## Build

```sh
# Simulator build (what CI's test-ios job does):
bazel build //domains/games/apps/wordchains_ios:WordChains \
  --ios_minimum_os=17.0 \
  --apple_platform_type=ios

# Signed device build for the App Store (what the release workflow does;
# requires the distribution cert in a keychain and the provisioning profile
# at domains/games/apps/wordchains_ios/WordChains.mobileprovision):
bazel build //domains/games/apps/wordchains_ios:WordChains \
  --ios_minimum_os=17.0 \
  --ios_multi_cpus=arm64 \
  --define=ios_release_signing=true
```

## Known Issues

- **`manual` tags on the Apple bundling targets:** `ios_application` and
  `ios_unit_test` transition to an iOS target platform before
  `target_compatible_with` is evaluated, so constraints alone can't keep
  Linux CI off them (Linux analysis fails resolving an Apple C++ toolchain
  instead of skipping). They are tagged `manual` and built by explicit label
  in the `test-ios` CI job and the release workflow.

## Setup TODOs

The following must be completed before the first App Store release.

### 1. Apple Developer Account

- [x] Enroll in the [Apple Developer Program](https://developer.apple.com/programs/) ($99/year)
- [ ] Accept all agreements in [App Store Connect](https://appstoreconnect.apple.com/)

### 2. App Store Connect — App Registration

- [x] Create a new app record in App Store Connect
  - Bundle ID: `com.muchq.wordchains`
  - SKU: `wordchains-ios`
  - Primary language: English
- [ ] Fill in app metadata (description, keywords, category: Games > Word)
- [ ] Upload screenshots for required device sizes:
  - iPhone 6.9" (iPhone 16 Pro Max)
  - iPhone 6.7" (iPhone 15 Plus)
- [ ] Set age rating (likely 4+, no objectionable content)
- [ ] Set pricing (Free)

### 3. App Store Connect API Key (for CI)

This is required for automated uploads from GitHub Actions.

- [x] Go to [App Store Connect > Users and Access > Integrations > App Store Connect API](https://appstoreconnect.apple.com/access/integrations/api)
- [x] Generate a new API key with **App Manager** role
- [x] Note the **Key ID** and **Issuer ID**
- [x] Download the `.p8` private key file (only available once)
- [x] Add the following GitHub Actions secrets to the `muchq/MoonBase` repository:

| Secret Name | Value |
|---|---|
| `APP_STORE_CONNECT_API_KEY_ID` | The Key ID from App Store Connect |
| `APP_STORE_CONNECT_ISSUER_ID` | The Issuer ID from App Store Connect |
| `APP_STORE_CONNECT_API_KEY` | Base64-encoded contents of the `.p8` file: `base64 -i AuthKey_XXXXXXXXXX.p8` |

### 4. Code Signing

- [x] Create an **iOS Distribution** certificate in the Apple Developer portal
- [x] Create a provisioning profile for `com.muchq.wordchains` (App Store distribution)
- [x] For CI signing, add these additional GitHub Actions secrets:

| Secret Name | Value |
|---|---|
| `IOS_DISTRIBUTION_CERT_P12` | Base64-encoded .p12 distribution certificate |
| `IOS_DISTRIBUTION_CERT_PASSWORD` | Password for the .p12 file |
| `IOS_PROVISIONING_PROFILE` | Base64-encoded .mobileprovision file |

The CI wiring already exists: when the secrets are present, the release
workflow imports the certificate into a throwaway keychain, decodes the
profile to `domains/games/apps/wordchains_ios/WordChains.mobileprovision`
(gitignored), and builds a signed device IPA with
`--ios_multi_cpus=arm64 --define=ios_release_signing=true`. Until then it
falls back to an unsigned simulator build and skips the App Store upload.

> **First-release check:** entitlements are derived from the provisioning
> profile by `rules_apple`. If the first signed build fails codesigning or
> upload validation, an explicit `entitlements` attribute on the
> `ios_application` may be needed.

### 5. App Icon

A placeholder icon ships at
`Sources/Resources/Assets.xcassets/AppIcon.appiconset/icon-1024.png`. To replace
it, keep the filename or update `Contents.json`: 1024x1024 PNG, RGB with no
alpha. `:app_store_test` enforces those rules, plus `arm64` in
`UIRequiredDeviceCapabilities` and `ITSAppUsesNonExemptEncryption` = false, on
Linux CI.

### 6. Word Graph Bundle

The app bundles `word_graph.json` — the same graph format produced by the Rust
`wordchains` CLI. The Bazel build generates this automatically via the
`//domains/games/apps/wordchains:generate_graph_json` rule.

No manual steps needed here; the BUILD.bazel aliases this artifact.

## Versioning

- **`CFBundleShortVersionString`** (marketing version) — bump in `Info.plist` to trigger a release
- **`CFBundleVersion`** (build number) — auto-set from `github.run_number` in CI

To release a new version:

1. Bump `CFBundleShortVersionString` in `Info.plist`, and add the same
   version to `kIosVersions` in `domains/games/apis/games_hub/client_tag.h`.
   The hub counts each session mint under its app version; a version missing
   there counts as `ios/other`, and `client_tag_test` fails until it's added.
   `hub_e2e_test` pins every counter series, so add the version's
   `hub_session_mints` line there too. Add the version's entry, with what
   changed for players, to the top of `Sources/Models/Changelog.swift`; About
   shows it, and `WordChainsUITests` fails without it.
   If the hub is about to need something only this version has, raise
   `kMinIosVersion` beside it, in a later change: once the version is live in
   the App Store, since older apps are sent there to update.
2. Merge to `main`
3. Once `main` is green, CI tags `wordchains-ios-v<VERSION>` and builds a signed device IPA
4. IPA uploads to App Store Connect / TestFlight via `fastlane pilot`
   (once secrets are configured)
5. Submit for review in App Store Connect (still manual; automatable later
   with `fastlane deliver` or the App Store Connect API)

The tag is created before the build. If the build or upload fails, fix it and
bump the version: the fix's merge releases the new one. Re-running the failed
run replays its own copy of the workflow, broken step included, and a deleted
tag is only noticed by the next green `main`. Pushing a tag by hand releases
nothing: it marks that version as already shipped.

## Racing on the games hub

**Race friends** on the menu speaks the games hub's play stream
(`wss://api.muchq.com/games/v2/play`, `domains/games/apis/games_hub`): the
session mint, then the JSON-text socket, the same protocol the web lobby speaks.
`Sources/Hub` holds the wire codec (`HubWire`), the race state and the client
(`RaceSession`), and the socket (`HubSocket`); the hub checks every word, so
the app holds no race rules. The resume token is kept in the Keychain, this
device only, so a restored backup can't put a second phone on the same seat;
a token from 0.1.2 or earlier is read from `UserDefaults` until the first
dial moves it there (and stays there if the Keychain refuses it), which is why
the privacy manifest still declares `UserDefaults`. There
is no chat. The single-player modes need no network.

**App Privacy** (App Store Connect, and `Sources/Resources/PrivacyInfo.xcprivacy`,
which `:app_store_test` requires while the code uses `UserDefaults`): racing sends
a server-minted player id (**Identifiers → User ID**) and the race's words
(**Gameplay Content**) to the hub, for app functionality only, not linked to the
person, no tracking.

**App Review notes:** alone in the room, a reviewer can **Practice**: **Race
friends → Create a room → Practice** races the clock with
nothing recorded. To see a real race, open `https://muchq.com/games/room/<code>`
in a browser, join the same table as a second seat (which ends any practice),
and tap **Start the race** in the app.

## Architecture

The iOS app reuses the `wordchains` Rust library indirectly:

- **Same graph format** — loads `word_graph.json` (JSON-serialized `Graph` struct)
- **Same algorithms** — BFS shortest path and all-shortest-paths are reimplemented in Swift
  following the exact same algorithm structure as `graph.rs` in the Rust lib
- **Same dictionary** — filtered ENABLE (`wordchain_race:filtered_enable_words`), the list
  races accept with archaic-only variants excluded. Puzzles start and end on SCOWL's
  common words (`wordchain_race:common_words.txt`, bundled with its notice). A tapped
  word's definition is WordNet 3.1's (`:definitions`, built by `libs/wordnet` and
  bundled with `WORDNET_LICENSE`); about a quarter of ENABLE's words have none.

```
wordchains (Rust lib)
  └─ generate-graph ──► word_graph.json ──► bundled in iOS app
                                               │
wordchains_ios (Swift)                         │
  └─ WordGraph.swift ◄─── loads JSON ─────────┘
  └─ shortestPath()    (same BFS as Rust bfs_for_target)
  └─ allShortestPaths() (same BFS as Rust find_all_shortest_paths)
```
