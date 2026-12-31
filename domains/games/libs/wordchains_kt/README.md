# Word Chains core for Android

The rules of Word Chains in plain Kotlin, ported from `wordchains_ios/Sources/Models` for the Android app ([#1811](https://github.com/muchq/MoonBase/issues/1811)). It has no Android dependency, so it builds and tests in Bazel with everything else. It uses `java.time`, so the app needs `minSdk` 26; [the app](../../apps/wordchains_android)'s lint checks that.

It covers solo play: the word graph, puzzles, Quick Play, the Daily Challenge, Time Attack, scoring, stats, and share text. Races are not ported.

`Game` plays. Each move replaces its immutable `state`, for the app to show, and a finished puzzle or sprint replaces `stats`, for the app to save. Its clock must keep counting while the phone sleeps: pass `{ SystemClock.elapsedRealtime().milliseconds }`.

`WordGraph` is built from `race_words.txt` rather than `word_graph.json`; `WordGraphTest` checks it equals the graph iOS ships.

Every client must deal the same daily puzzle. `DailyPuzzleTest` reads the vectors the web tests read, in `wordchains_site/test`. A change to the word lists changes `daily_puzzles.tsv`.

```bash
bazel test //domains/games/libs/wordchains_kt/...
```
