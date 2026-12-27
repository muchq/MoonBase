# TippyCasts

TippyCasts plays podcasts, local music, and timed sound mixes on iPhone
(iOS 26 and later). Use [saved playlists](#saved-playlists) to combine all
three, or jump to [timed mixes](#timed-mixes) and [local music](#local-music).

## Architecture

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
- [PlaybackQueue.swift](Sources/PodcastKit/PlaybackQueue.swift) defines the items
  in Up Next. [Player.swift](Sources/PodcastKit/Player.swift) manages pending
  items. [Library.swift](Sources/PodcastKit/Library.swift) stores saved playlists
  separately so edits to the live queue leave the saved copy intact.
- `Sources/App` — SwiftUI, `AVPlayer`, Now Playing and remote commands, and the
  background `URLSession` that moves download bytes.
  In the podcast library, drag rows to reorder them or long-press for actions
  (Move to Folder, Unsubscribe; Rename, Delete for a folder).
  iOS only.

## Testing

Run the PodcastKit tests from the repository root with Swift 6.2 on
macOS or Linux. On Debian or Ubuntu, install `libsqlite3-dev` first.

```sh
swift test --package-path domains/media/apps/podcasts_ios
```

The Linux run also exercises the `CSQLite` module map. If the Swift 6.2
Debian toolchain reports an undefined reference to `swift::threading::fatal`
in `libswiftObservation.so`, append `-Xlinker --allow-shlib-undefined` for
that local test run only. This defers shared library symbol checks to runtime.

On macOS, [ci.sh](ci.sh) shows the Bazel commands and simulator flags for
building TippyCasts and running PodcastKitTests. The
[iOS workflow](../../../../.github/workflows/ios.yml) runs the script with
Xcode and the selected simulator runtime.

The [UI test workflow](../../../../.github/workflows/podcasts-ios-ui.yml)
runs `PodcastsUITests` with a temporary library (`-demo`) and animations
disabled (`-noAnimations`).
Download the `podcasts-ios-screenshots` artifact to inspect the simulator screens.
A failed test's screen recording and element tree are in `podcasts-ios-failures`.
For the folder and settings tests, `redraws` there lists each redraw of the
library and its menu, since a redraw can take a menu tap (#1989).

`Tests/PodcastKitTests/FixtureFeeds.swift` contains excerpts from five real
feeds. To check a full OPML export locally, set `PODCASTS_LOCAL_OPML` to its absolute
path. Keep the export out of version control.

```sh
PODCASTS_LOCAL_OPML=/path/to/export.opml swift test --package-path domains/media/apps/podcasts_ios --filter OPMLTests
```

## Release

See the [TestFlight release guide](docs/RELEASE.md) for setup and checks.
`Info.plist` allows plain HTTP because some feeds and episode downloads still
use it. Explain that exception during App Review.

## Library backgrounds

In Settings → Appearance, choose **System** to follow your iPhone or select
**Light** or **Dark** with any background. Landscape shows sunrise in Light
and dusk in Dark. Use Fade in Light or Dim in Dark to soften the background.
Animations pause with Reduce Motion or Low Power Mode.

Deep Space layers a turning star field and orbiting moon over a pre-rendered
nebula. To regenerate the two skies and the ringed planet with Swift and
ImageMagick, run `swiftc -O tools/DeepSpace.swift -o /tmp/space && /tmp/space`
from this directory.

## Podcast backgrounds

Turn on **Settings → Appearance → Random Pastel Backgrounds** to use
gradients on podcast pages. This starts off and applies to both existing
and new subscriptions. It leaves the library background unchanged.

For one show, open **☰ → Podcast Settings → Appearance → Random Pastel
Background**. **Default** follows the global switch and shows its current
value. **Always** and **Never** override it. Shows enabled in 0.1.46 keep
**Always**. Other shows start on **Default**.

Reopening a show picks another gradient. The background stays still while
you scroll or play an episode.

Eight light and dark pairs ship in `Sources/Resources`. To regenerate them
offline from this directory, run `swift tools/Pastels.swift` with ImageMagick
(`convert`) installed.

## Saved playlists

Open **Podcasts → ☰ → Playlists** or pin Playlists in **Settings → Tab Bar**.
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

Open **Podcasts → ☰ → Music** or pin Music in **Settings → Tab Bar**.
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

**Play** and **Shuffle** top every list of songs; tap a song to start there.
Hold a song, album, artist or playlist to play it next or last, even while
listening to a podcast.
Use **Up Next** to play, reorder or remove queued items. Choose **☰ →
Clear Up Next → Clear All** to remove everything upcoming (a **Clear**
button on the player's Up Next and Now Playing).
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
