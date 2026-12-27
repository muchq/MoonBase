# Word Chains core for Android

The rules of Word Chains in plain Kotlin, ported from `wordchains_ios/Sources/Models` for the Android app ([#1811](https://github.com/muchq/MoonBase/issues/1811)). It has no Android dependency, so it builds and tests in Bazel with everything else. It uses `java.time`, so the app needs `minSdk` 26 or core library desugaring; nothing here checks that.

It covers the word graph, puzzle words, random puzzles, and the daily puzzle. Game state, Time Attack, and the games hub's wire types are not ported yet.

`WordGraph` is built from `race_words.txt` rather than `word_graph.json`; `WordGraphTest` checks it equals the graph iOS ships.

Every client must deal the same daily puzzle. `DailyPuzzleTest` reads the vectors the web tests read, in `wordchains_site/test`. A change to the word lists changes `daily_puzzles.tsv`.

```bash
bazel test //domains/games/libs/wordchains_kt/...
```
