# podcasts_ios

iPhone podcast player. Plan and milestones: #1816.

- `Sources/PodcastKit` — Foundation-only core: RSS and OPML parsing, the
  SQLite library (system SQLite, versioned migrations in `Library.migrations`),
  feed refresh with conditional GET, and the player's state behind
  `AudioEngine`.
- `Sources/PodcastKit/Directory.swift` — search: Apple's public directory
  (iTunes Search API, no key, ~20 requests/minute). The search box also takes
  a feed URL or a `podcasts.apple.com` link.
- `Sources/PodcastKit/Downloads.swift` — downloads: requests live in the
  library so they survive a relaunch; `sync()` reconciles the library, the
  files and the transport; a storage cap evicts played, then oldest.
- `Sources/PodcastKit/Shelf.swift` — the library screen's layout: folders
  (one level; a podcast is in at most one), then unfiled podcasts. Order is manual:
  podcasts share one `position`, so reordering a list trades positions among
  its members; filing a podcast puts it last in its new list. "Sort A–Z" is a
  one-time sort of one list, as a starting point.
- `Sources/PodcastKit/Transcript.swift` — transcripts: VTT and SRT cues
  (read by content, not by declared type), stored per episode and searched
  through FTS5; a fetcher tries an episode's publisher links, VTT first.
  Opening a transcript fetches it if needed; downloaded episodes get theirs
  ahead, on refresh. Search matches every word, the last as a prefix from
  three characters. Without one, a downloaded episode can be transcribed on
  the phone (SpeechAnalyzer) when asked; the publisher's always replaces it.
- `Sources/App` — SwiftUI, `AVPlayer`, Now Playing and remote commands, and the
  background `URLSession` that moves download bytes.
  No edit mode: rows drag to reorder, and a long press opens a row's actions
  (Move to Folder, Unsubscribe; Rename, Delete for a folder).
  iOS only.

## Testing

```bash
swift test                        # PodcastKit, on macOS or Linux (needs libsqlite3-dev)
bazel test //domains/media/apps/podcasts_ios:PodcastKitTests   # macOS: simulator
bazel build //domains/media/apps/podcasts_ios:Podcasts         # macOS
```

`test-ios` (`ios.yml`, via `ci.sh`) runs all three on macOS when this directory
changes. `PodcastsUITests` (`podcasts-ios-ui.yml`) launches the app with
`-demo` — a throwaway library seeded by `DemoLibrary`, no network — and
`-noAnimations`, and uploads its screenshots as the `podcasts-ios-screenshots` artifact. No CI job runs `swift test` on Linux, so the `CSQLite` module map is
checked only locally.

`Info.plist` allows arbitrary loads: feeds and enclosures are still served over
plain `http` (one in the author's own subscriptions), and App Review will ask
why.

`Tests/PodcastKitTests/FixtureFeeds.swift` is a frozen excerpt of five real
feeds. To check a full OPML export without committing it:
`PODCASTS_LOCAL_OPML=/path/to/export.opml swift test --filter OPMLTests`.

## Release

TestFlight via `release-podcasts-ios.yml`; setup in [`docs/RELEASE.md`](docs/RELEASE.md).

## Music library diagnostic (#1895)

The normal app and TestFlight release omit the diagnostic and its permission
description. To measure a real library, use a Mac with a development signing
identity and a matching profile for `com.muchq.podcasts` that includes the
iPhone. Put the development profile at `Podcasts.mobileprovision` in this
directory (gitignored). The existing signing flag selects that profile.
From the repository root, run:

```bash
bazel build //domains/media/apps/podcasts_ios:Podcasts \
  --remote_download_outputs=toplevel --ios_minimum_os=26.0 \
  --ios_multi_cpus=arm64 --define=ios_release_signing=true \
  --define=podcasts_music_probe=true
```

Install the signed app from the resulting IPA on the iPhone. Launch without
`-demo`, then open **Podcasts → ⋯ → About → Music Library Diagnostic → Check
Songs**. Allow access when prompted. The scan checks the songs visible to
`MPMediaQuery.songs()` without playing or queuing them. The UI test uses
labeled sample counts with `-demo` and never requests permission.

Record only aggregate results on [#1895](https://github.com/muchq/MoonBase/issues/1895).
Report total songs, with and without an asset URL, and the breakdown of songs
with URLs (playable, protected, unplayable, check failed). A missing URL alone
doesn't establish DRM. An AVFoundation playability check isn't a listening test.
If checks fail, retry before deciding. If useful, download a cloud song and
repeat to see whether availability changes.

Choose local playback if the songs you want are playable directly. If coverage
is poor and you host the music, evaluate Subsonic/Navidrome. Otherwise defer
music. Record the decision and rationale with the counts before closing #1895.
