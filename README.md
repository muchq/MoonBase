# MoonBase

[![Test and Publish](https://github.com/muchq/MoonBase/actions/workflows/publish.yml/badge.svg)](https://github.com/muchq/MoonBase/actions/workflows/publish.yml)

MoonBase is a polyglot monorepo for games, media apps, web services, and developer tools.
Projects are grouped by domain so you can follow a feature from a client to its API
and the libraries behind it. For example, [1d4 on the web](domains/games/apps/1d4_web)
and the [chess MCP server](domains/games/apis/mcpserver) both use the
[1d4 chess indexer](domains/games/apis/one_d4).

## Deployed Projects

| Project | What you can do | Source or docs |
| --- | --- | --- |
| [muchq.com](https://muchq.com) | Explore the projects and join multiplayer games at [Games Hub](https://muchq.com/games). | [Games backend](domains/games/apis/games_hub) |
| [Word Chains](https://wordchains.uk/play/) | Change one letter at a time to reach a target word. Play the same daily puzzle on the web and iPhone. | [Web](domains/games/apps/wordchains_site) · [iOS](domains/games/apps/wordchains_ios) |
| [1d4.net](https://1d4.net) | Browse indexed chess games and run ChessQL queries. | [Web client](domains/games/apps/1d4_web) |
| 1d4 MCP | Connect an MCP client to `https://mcp.1d4.net/mcp` for chess indexing and Chess.com lookups. | [Server and setup](domains/games/apis/mcpserver) |
| [iili.uk](https://iili.uk) | Create short links. | [Web client](domains/iili/apps/iili_web) · [API](domains/iili/apis/iili) |
| [tty1.uk](https://tty1.uk) | Chat with a model served by microgpt. | [Inference service](domains/ai/apis/microgpt_serve) |
| [ast.lol](https://ast.lol) | Learn to parse and transform syntax trees through graded exercises. | [Course](domains/edu/apps/ast_lol) |

The [deployment guide](docs/DEPLOYMENT.md) maps public routes to services and shows how they exchange data.

## Repository Structure

Under [`domains/`](domains), look for clients and command-line tools in `apps/`,
services in `apis/`, and reusable code in `libs/`. Each domain uses the directories it needs.

| Domain | What lives here |
| --- | --- |
| [AI](domains/ai/README.md) | Model training and inference with microgpt, next-concept models, and [impact-mcp](docs/IMPACT_MCP.md). |
| [Chat](domains/chat/README.md) | The Yochat real-time chat server and its library. |
| [Education](domains/edu/README.md) | The ast.lol course and its browser-based grader. |
| [Games](domains/games/README.md) | Word Chains, chess indexing, chess and Go engines, and multiplayer rooms. |
| [Graphics](domains/graphics/README.md) | Ray tracing, image filters, and rendering tools. |
| [iili](domains/iili/README.md) | The URL shortener and its standalone web client. |
| [Leet](domains/leet/README.md) | C++ algorithm exercises and C string utilities. |
| [Media](domains/media/README.md) | [TippyCasts](domains/media/apps/podcasts_ios/README.md), an iPhone app that combines podcasts, local music, and timed sound mixes in one queue. |
| [Platform](domains/platform/README.md) | Shared HTTP libraries, logging, metrics, and service usage statistics. |

## Getting Started

For a quick first test, run the Word Chains game rules from the repository root
with Node.js 24. This suite uses Node's built-in test runner and needs no package install.

```sh
node --test domains/games/apps/wordchains_site/test/game.test.mjs
```

For a larger change, start with the project's README for toolchain and platform
requirements. MoonBase uses [Bazel](https://bazel.build/) for the main build.
[.bazelversion](.bazelversion) pins the version.

- [Build and IDE setup](docs/BUILD_AND_IDE.md) covers Bazel commands and dependency downloads.
- [Testing notes](docs/TESTING.md) explain how to check that a test catches regressions.
- [Working agreement](docs/WORKING_AGREEMENT.md) describes review, CI, and release practices.
- [Importing projects](docs/IMPORTING.md) covers bringing an existing project into MoonBase.

<p align="center">
  <img src="domains/graphics/data/moon.gif" alt="MoonBase">
</p>
