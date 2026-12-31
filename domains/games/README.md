# Games Domain

Game engines, services, and libraries.

## Deployed

- [**1d4**](https://1d4.net) — Chess game indexer web UI ([1d4_web](apps/1d4_web)); browse games, enqueue indexing, run ChessQL queries.

## APIs

- [**Games Hub**](apis/games_hub): opal-cpp event-stream backend for the lobby, golf, castle, rummy, chess and thoughts (#79).
- [**Mithril**](apis/mithril): Rust-based game service.
- [**Mithril v2**](apis/mithril_v2): Mithril's word-ladder solver in Gleam, built with rules_gleam.
- [**1d4.net**](apis/one_d4): Chess analysis service.
- [**MCPServer**](apis/mcpserver): Multi-protocol game server.

## Apps

- [**FlippyMem**](apps/flippymem): A simple memory game (web-based).
- [**Chess Demo**](apps/chess_demo): Demonstration application for chess-related functionality.
- [**1d4 Web**](apps/1d4_web): Lightweight web UI for the one_d4 chess game indexer — browse indexed games (with username search), enqueue index requests, run ChessQL queries. Vanilla HTML/JS/CSS; deployed at [1d4.net](https://1d4.net).
- [**Wordchains**](apps/wordchains): Interactive solver for Lewis Carroll's "Doublets" (Word Ladder) game. Supports graph generation, shortest path finding, and exploring all paths between words.
- [**Wordchains iOS**](apps/wordchains_ios): SwiftUI iOS app for the Word Chains puzzle game. Quick Play, Daily Challenge, and Time Attack modes. Reuses the same word graph and algorithms as the CLI.
- [**Wordchains Android**](apps/wordchains_android): Jetpack Compose app with the same three solo modes. Built with Gradle; not yet on Google Play.

## Libraries

- [**Cards**](libs/cards): C++ library for card game logic and deck management.
- [**Chess.com Client**](libs/chess_com_client): API client for interacting with Chess.com.
- [**Chess.com C++ Client**](libs/chess_com_cpp): Smithy-generated client for the Chess.com endpoints used by the C++ index worker.
- [**ChessQL**](libs/chessql): Query language/engine for chess data.
- [**Chess C++**](libs/chess_cpp): PGN parsing, replay, and board queries for the C++ index worker, on a vendored Disservin/chess-library.
- [**Chess Play**](libs/chess_play): chess at a games-hub table — full rules, a Fischer clock, a variant's opening, and the stored row.
- [**1d4 Motifs**](libs/one_d4_motifs): The motif detectors — positions in, `motif_occurrences` rows out. Shared by the batch indexer and the analyze RPC.
- [**Wordchains**](libs/wordchains): Core graph algorithms and data structures for word chain puzzles.

## Protos

- **Golf/Cards Protos**: Protocol buffer definitions for various game services.
