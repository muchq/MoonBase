# Deployment topology

Every container in the production flow, every public name that reaches one, and
how data moves between them. `forgejo` and its `git.muchq.com` vhost run on the
same host but sit outside that flow, so they are not drawn.

Hand-maintained. Nothing checks most of it against
`deploy/consolidated/compose.yaml`; the exception is the service-to-service
HTTP calls compose declares, which `deploy_config_test` pins, along with
every `LOG_DIRS` source having a mount to read. The `sql` edges are compose's
too, as libpq URLs, which that pin does not match; prometheus's own scrape
targets live in `o11y/prometheus.yml`, which it does not read.

Node ids are compose service names wherever a container exists. `ui_*` are
muchq.com routes. The diagram also shows the iOS app, public names, and S3.

Arrow direction follows the label: `http` and `sql` point the way the call
goes, `logs`, `metrics` and `events` the way the data moves. `games_hub`
calls `deja` (`DEJA_URL`), and what comes back is deja's prediction.

Every request *from outside* reaches a service through caddy. Plenty of
traffic inside does not, because it is made between containers on
`app_network`. Nine of those are application calls: mcpserver to one_d4
(`ONE_D4_BASE_URL`) and to one_d4_v2 (`ONE_D4_V2_BASE_URL`), games_hub to
deja (`DEJA_URL`), to microgpt-serve for the room bot (`MICROGPT_URL`) and
to mithril for `/wordchain` in room chat (`MITHRIL_URL`), to chess_engine
for a chess bot's moves (`CHESS_ENGINE_URL`), to go_engine for a go bot's moves
(`GO_ENGINE_URL`), to one_d4 to index the players
of a game that ended published (`ONE_D4_URL`), and prom_proxy to
prometheus (`PROMETHEUS_URL`). Every
service's OTLP export to otelcol is another, and prometheus scrapes otelcol
and cadvisor on top. The diagram draws all of them.

That matters beyond the picture, but narrowly: a call that skips caddy is in
no *access log*, so it reaches no rollup computed from one — `/stats/v1`'s
summary, services, agents and countries — and no deja event from that
source. It does not
follow that the work is unrecorded. one_d4 writes its own query events, the
shipper carries them under their own partition, and `/stats/v1/one_d4/queries`
reports them with mcpserver's calls tagged `source=mcp`. So the MCP number on
the services rollup is arrivals at `mcp.1d4.net`, and the MCP number on the
query rollup is the work one_d4 did; `source.go` puts it as edge source
counts arrivals, service-local source counts work.

The other callees count their callers the same way. aura and server_pal
record `http_server_requests_by_caller`: `edge` for anything caddy
forwarded, `games_hub` or `mcpserver` for a direct call whose User-Agent
names it, `other` for any other. Each callee's page on `/metrics` has a
Callers group — deja, microgpt-serve and mithril split the hub's calls
from the public ones, one_d4_v2 mcpserver's — and `deploy_config_test` fails when
compose wires a caller the rails do not name. No callee publishes a port
on the host, so a request that reaches one without caddy came from inside
`app_network` and names whatever caller it claims. Prometheus keeps seven
days,
so this split is live, not history. Health probes are `other`, so edge and
the named callers do not sum to Serving.

games_hub writes its own events for the same reason, and a stronger one: a
session opens one socket and every room, world, table, game and message
rides it, so the access log counts a connection and never a game.
`/var/log/games_hub/game_events.log` gets a line for each room made, each
join, each reshape of a world, each thing said, each table dealt, each
game that ended and each room that emptied — every line tagged with the
room it happened in, so an evening reads back as a session — and rides the
shipper under its own partition (#1571), where `/stats/v1/games_hub/events`
reports them per day.

`deploy_config_test` checks the service-to-service HTTP calls compose
declares, both ways: that each names something the network resolves, and
that the diagram draws the edge — pointing caller to callee where the label
says `http`.

Dashed borders mark the `stats` compose profile: `stats` and `log_shipper` need
S3 credentials, so `docker compose up -d` leaves them out.

```mermaid
flowchart LR
  subgraph cf["Cloudflare"]
    muchq_com["muchq.com"]
    iili_uk["iili.uk"]
    one_d4_net["1d4.net"]
    tty1_uk["tty1.uk"]
  end

  subgraph ios["iOS apps"]
    wordchains_ios["Word Chains"]
  end

  subgraph ingress["Host ingress"]
    api_muchq["api.muchq.com"]
    i_iili_uk["i.iili.uk"]
    gpt_muchq["gpt.muchq.com"]
    api_1d4["api.1d4.net"]
    mcp_1d4["mcp.1d4.net"]
    cmptr["consolidated.cmptr.info"]
  end

  subgraph ui["muchq.com routes"]
    ui_games["/games"]
    ui_tracy["/tracy"]
    ui_posterize["/posterize"]
    ui_wordchains["/wordchains"]
    ui_iili["/iili"]
    ui_stats["/stats"]
    ui_deja["/deja"]
    ui_metrics["/metrics"]
  end

  subgraph edge["Host edge"]
    caddy["caddy"]
  end

  subgraph apps["Applications"]
    games_hub["games_hub"]
    one_d4["one_d4"]
    one_d4_worker["one_d4_worker"]
    one_d4_v2["one_d4_v2"]
    mcpserver["mcpserver"]
    portrait["portrait"]
    mithril["mithril"]
    mithril_v2["mithril_v2"]
    chess_engine["chess_engine"]
    go_engine["go_engine"]
    posterize["posterize"]
    microgpt-serve["microgpt-serve"]
    iili["iili"]
    deja["deja"]
    stats["stats"]:::gated
    log_shipper["log_shipper"]:::gated
    prom_proxy["prom_proxy"]
  end

  subgraph data["Data"]
    shared_postgres[("shared_postgres")]
    s3[("S3")]
  end

  subgraph obs["Observability"]
    otelcol["otelcol"]
    prometheus["prometheus"]
    cadvisor["cadvisor"]
    node_exporter["node_exporter"]
  end

  muchq_com -->|ui| ui_games
  muchq_com -->|ui| ui_tracy
  muchq_com -->|ui| ui_posterize
  muchq_com -->|ui| ui_wordchains
  muchq_com -->|ui| ui_iili
  muchq_com -->|ui| ui_stats
  muchq_com -->|ui| ui_deja
  muchq_com -->|ui| ui_metrics

  ui_games -->|http| api_muchq
  ui_tracy -->|http| api_muchq
  ui_posterize -->|http| api_muchq
  ui_wordchains -->|http| api_muchq
  ui_iili -->|http| api_muchq
  ui_stats -->|http| api_muchq
  ui_deja -->|http| api_muchq
  ui_metrics -->|http| api_muchq

  wordchains_ios -->|http| api_muchq

  iili_uk -->|http| api_muchq
  iili_uk -->|http| i_iili_uk
  one_d4_net -->|http| api_1d4
  one_d4_net -->|http| mcp_1d4
  tty1_uk -->|http| gpt_muchq

  api_muchq -->|http| caddy
  i_iili_uk -->|http| caddy
  gpt_muchq -->|http| caddy
  api_1d4 -->|http| caddy
  mcp_1d4 -->|http| caddy
  cmptr -->|http| caddy

  caddy -->|http| games_hub
  caddy -->|http| portrait
  caddy -->|http| mithril
  caddy -->|http| mithril_v2
  caddy -->|http| posterize
  caddy -->|http| microgpt-serve
  caddy -->|http| one_d4
  caddy -->|http| one_d4_v2
  caddy -->|http| iili
  caddy -->|http| stats
  caddy -->|http| deja
  caddy -->|http| mcpserver
  caddy -->|http| prom_proxy

  mcpserver -->|http| one_d4
  mcpserver -->|http| one_d4_v2
  deja -->|events| games_hub

  games_hub -->|sql| shared_postgres
  games_hub -->|http| microgpt-serve
  games_hub -->|http| mithril
  games_hub -->|http| chess_engine
  games_hub -->|http| go_engine
  games_hub -->|http| one_d4
  one_d4 -->|sql| shared_postgres
  one_d4_worker -->|sql| shared_postgres
  one_d4_worker -->|http| games_hub
  iili -->|sql| shared_postgres
  stats -->|sql| shared_postgres

  caddy -.->|logs| deja
  games_hub -.->|logs| deja
  caddy -.->|logs| log_shipper
  one_d4 -.->|logs| log_shipper
  games_hub -.->|logs| log_shipper
  log_shipper -.->|logs| s3
  s3 -.->|logs| stats

  games_hub -.->|metrics| otelcol
  one_d4 -.->|metrics| otelcol
  one_d4_worker -.->|metrics| otelcol
  one_d4_v2 -.->|metrics| otelcol
  mcpserver -.->|metrics| otelcol
  portrait -.->|metrics| otelcol
  mithril -.->|metrics| otelcol
  mithril_v2 -.->|metrics| otelcol
  posterize -.->|metrics| otelcol
  microgpt-serve -.->|metrics| otelcol
  iili -.->|metrics| otelcol
  deja -.->|metrics| otelcol
  otelcol -.->|metrics| prometheus
  cadvisor -.->|metrics| prometheus
  node_exporter -.->|metrics| prometheus
  prometheus -.->|metrics| prom_proxy

  classDef gated stroke-dasharray: 5 5

  click games_hub "https://muchq.com/games"
  click portrait "https://muchq.com/tracy"
  click posterize "https://muchq.com/posterize"
  click mithril "https://muchq.com/wordchains"
  click iili "https://muchq.com/iili"
  click stats "https://muchq.com/stats"
  click deja "https://muchq.com/deja"
  click prom_proxy "https://muchq.com/metrics"
```

## Public names

Three SPAs on Cloudflare Workers and six caddy vhosts.

| Name | Served by | Reaches |
| --- | --- | --- |
| `muchq.com` | Workers, `muchq.github.io` repo | its routes call `api.muchq.com` |
| `iili.uk` | Workers, `domains/iili/apps/iili_web` | calls `api.muchq.com` |
| `1d4.net` | Workers, `domains/games/apps/1d4_web` | calls `api.1d4.net` |
| `api.muchq.com` | caddy | games_hub, portrait, prom_proxy, mithril, mithril_v2, posterize, microgpt-serve, one_d4, one_d4_v2, iili, stats, deja |
| `i.iili.uk` | caddy | iili — `GET`/`HEAD` `/r/*` short links. HEAD is the contract: link unfurlers use it |
| `gpt.muchq.com` | caddy | microgpt-serve |
| `api.1d4.net` | caddy | one_d4; stats for `GET /stats/v1/one_d4/*` only |
| `mcp.1d4.net` | caddy | mcpserver — `/mcp`, any method |
| `consolidated.cmptr.info` | caddy | nothing; static placeholder response |

`mcp.1d4.net` takes any method on purpose. GET opens the SSE probe and DELETE
ends a session, and both have to reach mcpserver to get a parseable 405 rather
than Caddy's empty 200 (#1325).

## muchq.com routes

The route names and the service names disagree, and nothing else in either repo
states the mapping. These are names, not a network path: the request still goes
out to `api.muchq.com` and through caddy.

| Route | Service |
| --- | --- |
| `/games` | games_hub |
| `/tracy` | portrait |
| `/posterize` | posterize |
| `/wordchains` | mithril |
| `/iili` | iili |
| `/stats` | stats |
| `/deja` | deja |
| `/metrics` | prom_proxy |

## iOS apps

Word Chains uses its bundled word graph for solo play. To race another player,
it gets a ticket with `POST https://api.muchq.com/games/v2/session` and opens a
WebSocket at `wss://api.muchq.com/games/v2/play`. Caddy sends both requests to
`games_hub`. Cloudflare Workers serves the app’s site, [wordchains.uk](https://wordchains.uk),
and its single-player web version at [/play](https://wordchains.uk/play), which runs
entirely in the browser on word lists served beside it.

The [TippyCasts site](../domains/media/apps/tippycasts_site/README.md) targets
`tippycasts.uk` with a static Cloudflare Worker. It needs no application backend.

## Callers outside this repo

The muchq.com nav links ten other sites. Three of them call in:

| Site | Calls |
| --- | --- |
| `1d4.net` | `api.1d4.net`, `mcp.1d4.net/mcp` |
| `iili.uk` | `api.muchq.com`, `i.iili.uk/r/` |
| `tty1.uk` | `gpt.muchq.com/microgpt/v1/chat` |

The other seven — snowbonk.com, hovercrap.com, 3xe.org, bitfear.net,
2n-1.org, sato-ni-haru-ga-kimashita.uk, p2bx.uk — are self-contained and
reach nothing here.

## Routes on api.muchq.com

A request with the wrong method is a 404, not a fall-through to another
matcher (#1468).

| Method | Path | Backend |
| --- | --- | --- |
| POST | `/games/v2/session` | games_hub |
| any | `/games/v2/play` | games_hub — websocket upgrade |
| GET | `/games/v2/chess.pgn`, `/games/v2/chess/*` | games_hub — the public chess feed and one game of it |
| POST | `/portrait/v1/trace` | portrait |
| GET | `/metrics/v1/*` | prom_proxy |
| POST | `/mithril/v1/wordchain` | mithril |
| POST | `/mithril/v2/wordchain` | mithril_v2 |
| POST | `/imagine/v1/blur`, `/imagine/v1/edges` | posterize |
| POST | `/microgpt/v1/generate`, `/microgpt/v1/chat` | microgpt-serve |
| GET | `/1d4/v1/health` | one_d4 |
| POST | `/1d4/v1/index` | one_d4 |
| GET | `/1d4/v1/index/*` | one_d4 |
| POST | `/1d4/v1/query` | one_d4 |
| POST | `/v2/analyze` | one_d4_v2 |
| POST | `/iili/v1/shorten` | iili |
| GET | `/iili/v1/r/*` | iili |
| GET | `/stats/v1/*` | stats |
| GET | `/deja/v1/*` | deja |
| POST | `/deja/v1/next` | deja |

## The log path

```
caddy writes /var/log/caddy/access.log and rolls it (roll_size 4mb, roll_keep 5)
  ├── deja tails the live file read-only, predicting the next request
  └── log_shipper uploads rolled files to S3 and deletes each one it uploads
        └── stats reads S3, aggregates into shared_postgres, serves /stats/v1
```

Caddy owns the rolling; the shipper never touches the live log. Retention is
tuned in the Caddyfile, not in log_shipper.

Two services write domain events down the same pipe, each under its own S3
partition and each rolling hourly into a host directory `LOG_DIRS` names:
`one_d4` its query events, `games_hub` its finished games. The rule every
writer obeys is the shipper's: the file being appended to carries no
timestamp in its name, and a rolled one does — that asymmetry is the only
thing keeping the shipper from uploading and deleting a live file.

## One-shot jobs

Not in the diagram: they sequence a deploy rather than carry data.

| Job | Runs before |
| --- | --- |
| `games_hub_db_init` | games_hub |
| `iili_db_init` | iili |
| `one_d4_migrate` | one_d4 |
| `stats_db_init` | stats |
