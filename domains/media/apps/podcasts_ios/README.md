# podcasts_ios

iPhone podcast player. Plan and milestones: #1816.

- `Sources/PodcastKit` — Foundation-only core: RSS and OPML parsing, the
  SQLite library (system SQLite, versioned migrations in `Library.migrations`),
  feed refresh with conditional GET, and the player's state behind
  `AudioEngine`.
- `Sources/App` — SwiftUI, `AVPlayer`, Now Playing and remote commands.
  iOS only.

## Testing

```bash
swift test                        # PodcastKit, on macOS or Linux (needs libsqlite3-dev)
bazel test //domains/media/apps/podcasts_ios:PodcastKitTests   # macOS: simulator
bazel build //domains/media/apps/podcasts_ios:Podcasts         # macOS
```

`test-ios` in `branch.yml` runs all three when this directory changes.

`Tests/PodcastKitTests/FixtureFeeds.swift` is a frozen excerpt of five real
feeds. To check a full OPML export without committing it:
`PODCASTS_LOCAL_OPML=/path/to/export.opml swift test --filter OPMLTests`.
