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

## Saved playlists

Open **Podcasts → ⋯ → Playlists** or pin Playlists in **Settings → Tab Bar**.
The music-list button in Up Next also opens the same saved playlists.

Queue episodes, songs and timed mixes, then open **Up Next → Playlists →
Save Up Next**. This saves the upcoming items on this device, excluding the
current item. Tap a playlist to rename it, reorder or remove entries, or
append the current Up Next list. Swipe a playlist to delete it.

Play replaces Up Next with a separate copy, so changing the queue leaves
the original intact. Previously finished episodes play again. Songs and
mixes can repeat. Removing a podcast also removes its episodes from saved
playlists. If this leaves a list empty, its name stays available so you can
append Up Next or swipe to delete it. These lists are separate from Apple's
Music library.

## Timed mixes

In Sound, raise a slider, choose a duration under **Add to Up Next**, then
choose **Play Next** or **Play Last**. Each item keeps a copy of the levels.
Pausing or taking a call freezes the countdown. When it finishes, playback
continues with the next item. The regular Sound play button still works
alongside a podcast and has its own fade timer.

## Local music

Open **Podcasts → ⋯ → Music** or pin Music in **Settings → Tab Bar**.
Enabling the tab starts indexing immediately if authorized. Otherwise,
open Music and grant access when ready. Only unprotected songs with asset URLs appear.
Download missing tracks in Apple's Music app and pull to refresh. Library
changes also refresh the catalog. Some downloads may still be inaccessible.

Use the sort menu in Music to choose **Name** or **Recently Added**.
Albums and Songs also offer **Artist**. Artists and Playlists offer **Song Count**.
Use the same menu to switch between A to Z and Z to A, newest and oldest
first, or most and fewest songs. Each section remembers its sort and the
direction for each sort. Recently Added uses the date a song joined
your music library, with collections ranked by their newest available song.
Sorting leaves album tracks, playlist entries and the current queue in place.

Tap a song to start there or shuffle a collection. Hold a song, album,
artist or playlist to play it next or last, even while listening to a podcast.
Use **Up Next** to play, reorder or remove queued items. Choose **Queue
Options (…) → Clear Up Next → Clear All** to remove everything upcoming.
This keeps the current item, music history, repeat setting and saved playlists.
Adding an episode during an album keeps the remaining tracks in order.
Music repeat turns off when the queue becomes mixed.

On relaunch the last visible tab returns. Songs resume paused at the saved
position. Stop Music clears the active music session and leaves the shared
queue intact. A local index in Caches is reused while the library modification
date matches. Pull to refresh to force a full scan. Missing tracks are skipped
after a successful scan.

On a phone, check a downloaded album with the screen locked, skip from
Control Center, and return to a paused episode. Simulator demo mode uses
generated audio and illustrations without reading a personal library.
