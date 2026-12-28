# games_hub — the games hub on opal-cpp event streams

The backend behind muchq.com/games — the lobby, golf, castle,
rummy, chess, pong, spades, go and wordchain — and its /golf and /thoughts pages, on opal-cpp's
streaming stack: a modeled protocol with generated async handlers
(ADR-0021), `SessionRegistry` fan-out with reconnect grace
(ADR-0017/0020/0022), the JSON-text browser wire (ADR-0018), and ticket
auth ahead of the 101. One session identity opens the one stream.

## The model (eleven namespaces)

- `model/games.smithy` — `moonbase.games`: the service, session identity
  (`POST /games/v2/session`), the public chess feed
  (`GET /games/v2/chess.pgn`), the two terminal stream errors, the one
  stream — `Play` at `/games/v2/play`, its `GameCommands`/`GameEvents`
  unions carrying the room layer's own cases plus one envelope member
  per tenant (`lobby`, `voice`, `golf`, `castle`, `rummy`, `chess`, `pong`, `spades`, `go`,
  `wordchain`) — and the game-agnostic room
  layer — rooms, chat, player info with room-scoped stats and the
  member's table (`PlayerInfo.table`: which game, which
  table, pending or in play, absent while idle — how the lobby tells who
  is free). Apart from `GameSummary.game` and `Table.game`, the
  word that names a table's game for the lobby, nothing here knows which
  game a table plays.
- `model/golf.smithy` — `moonbase.golf`: golf's vocabulary, nested under
  the `golf` member of each streaming union.
- `model/castle.smithy` — `moonbase.castle`: castle's vocabulary,
  the `castle` member of the same unions. A room hosts tables of any
  game (`GameSummary.game` says which); the shared lifecycle shapes
  (create/join/start/leave and their announcements) are reused, and each
  game's join is refused on the other game's table, so nobody is seated
  at a table whose vocabulary they do not speak. The room-wide
  `gameCreated` is the one event that crosses: a room hears every table
  in that table's own envelope.
- `model/rummy.smithy` — `moonbase.rummy`: rummy's vocabulary,
  the `rummy` member, on castle's terms: the shared lifecycle shapes, a
  join refused at another game's table, and moves that name their cards.
  Its shapes are all prefixed `Rummy`, since codegen flattens the
  namespaces into one.
- `model/chess.smithy` — `moonbase.chess`: chess's vocabulary, the
  `chess` member, on castle's terms except `startGame`, which is chess's
  own shape and names the clock. Shapes are prefixed `Chess`.
- `model/pong.smithy` — `moonbase.pong`: pong's vocabulary, the `pong`
  member, on chess's terms: `startGame` names the variant, and `frame`
  carries the rally. Shapes are prefixed `Pong`.
- `model/go.smithy` — `moonbase.go`: go's vocabulary, the `go`
  member, on chess's terms: `startGame` names the board, komi and clock,
  and the moves are `play` (a point), `pass` and `resign`. Shapes are
  prefixed `Go`.
- `model/wordchain.smithy` — `moonbase.wordchain`: the word ladder
  race's vocabulary, the `wordchain` member: `startGame` names the
  letters and seconds, and the moves are `play` (a word) and `retract`.
  Shapes are prefixed `Wordchain`.
- `model/lobby.smithy` — `moonbase.lobby`: the world's shapes — the
  `lobby` member of the room stream (`LobbyAction`, `LobbyUpdate`) and
  what they carry.
- `model/voice.smithy` — `moonbase.voice`: a room's voice — the
  `voice` member (`VoiceAction`, `VoiceUpdate`): joining and leaving it,
  and the WebRTC signals between its members.

A new game is one new model file and one more envelope member on the
room stream's unions, the way castle, rummy and the lobby joined. Codegen
flattens every namespace into `moonbase::games`, so shape names must be
unique across the ten files (a collision gets the foreign namespace's
name appended, which nothing here wants).

`leaveRoom` acknowledges the request with `roomLeft`. Its `roomId` names the
room the player left, or is empty if the player was already outside a room.

## The lobby's world

A world per room: a joined player is a position on the room's
surface, an RGB color in 0..1, and a shape (0 sphere, 1 cube, 2
pyramid), standing in one room's world. The surface is the room's:
the ground plane (`[x, 0, z]`, x and z within ±50); the inside
of a sphere, where a position is a point on the wall and the hub snaps
one within a unit of it into place and refuses one farther off; or the
glasshouse, that same plane inside four glass walls at its edges — the
floor's rules to the letter, since the glass is the boundary the plane
already had rather than somewhere to stand, and it is where the tape
lands (below). `createRoom` names the first one (absent: the plane), and
any member changes it with the lobby's `setGeometry`: everyone standing
is placed at the nearest point of the new surface and hears
`geometryChanged` with every placement, on every instance (the row
carries it, `rooms.geometry`). The plaza starts flat and changes the
same way, for this instance's life. `roomState` and `worldState` name
the surface. `join` answers the joiner with a `worldState` of everyone
else in that world and tells the rest of it `playerJoined`; `move` and
`shape` fan out as `playerMoved` and `shapeChanged`, never echoed and
never past the world's edge; `leave` — or a closed socket, alike — fans
out `playerLeft`. A session that has not joined hears nothing.
Out-of-bounds values and commands before a join are refused in-band as
`commandRejected`. Presence is never stored; only the room's surface
is. A slow reader's queue holds at most one move per walker (opal's coalescing
delivery); any other update to that reader starts a new key, so a move
never replaces one queued ahead of it (`MoveCoalescing`, pinned by
`move_coalescing_test`; the hub's use of it by `lobby_e2e_test`). The
rules and the map are `World` (`world.cc`), pinned by `world_test`.

Hosted by `GamesHub` (`hub.cc`) as the room stream's `lobby` member,
the world is the session's: its room's, or the plaza's — the well-known
room `plaza` — while unroomed; a `roomId` on `join` can only agree with
that. Joining, creating, or leaving a room leaves the world (the client
joins the new one), and so does a closed socket, at once, while the
seat parks for grace. Lobby traffic counts on `lobby_commands` and
`lobby_events`, castle's precedent; the world is per instance, like
the registry. `GamesHubHandler` implements the generated service: it
mints sessions itself and forwards the stream to the hub.

## A room's voice

Voice for the people in a room. Audio never reaches the hub:
browsers connect to each other over WebRTC, a full mesh capped at six
(`Voice::kCapacity`). The hub keeps who is in each room's voice and relays
each negotiation signal to the one peer it names. `join` answers the
joiner with a `roster` (everyone already in voice, and the ICE servers)
and tells each of them `joined`; the joiner offers to each member on its
roster, and later renegotiation is perfect negotiation with the smaller
playerId polite. Every join is a new epoch, carried on `roster` and
`joined`, and a `signal` names the epoch of the join it is for, so an
answer meant for someone who has since left and come back is refused
rather than applied to their new connection. A signal carries exactly one
of an offer/answer description (sdp ≤ 16384 characters) or a candidate
(each field ≤ 1024, `RTCIceCandidate.toJSON()` as it is, nulls read as
absent). Those bounds are the model's (`voice.smithy`): the generated
decoder refuses an event over them, in band, and it costs the command
bucket (opal ADR-0025). A signal reaches its
peer only if both are in the same room's voice — refused with one
reason whoever the peer is, so a signal cannot ask who is online.
Leaving voice, leaving the room (a sibling instance's drop included), and
a closed socket each fan out `left`; a resume does not restore voice,
since the peer connections died with the socket. Voice frames draw from
their own rate bucket, which holds a whole join's candidates. Like the
world, voice is per instance and nothing is stored. `VOICE_STUN_URLS`
(comma-separated) names the STUN servers every roster hands out; unset,
browsers reach each other only on one network. TURN, for browsers STUN
cannot connect, is still to come. The rules are `Voice`
(`voice.cc`), pinned by `voice_test`; the bytes by `voice_wire_test`.

## deja on the walls

A glasshouse's glass shows deja's tape. The hub is deja's
second consumer, and the tape is world state the hub owns: it polls
`GET /deja/v1/recent?after=<seq>` over `//domains/ai/libs/deja_cpp`
every one to two seconds (jittered), dedupes by `seq`, and fans each
new event to the world as a `tape` `LobbyUpdate` the way `playerMoved` goes out. A browser
never talks to deja and never asks where a splat goes: the splat point —
which wall, and where on it as two fractions — is a pure function of
`seq` (`splat.h`), so every client in the room draws the same event on
the same square inch, and no wall height rides the wire. `worldState`
hands a joiner the last 32 and `geometryChanged` hands the same 32 to
whoever was already standing in a room that has just become glass, so
nobody watches a blank wall the rest of the room can see.

The poll is gated on occupancy and best-effort. With nobody standing in a
glasshouse the hub sends deja no HTTP at all — the first joiner opens it,
the last leaver closes it, and a resume after an idle stretch starts from
the newest `seq` rather than replaying the backlog nobody watched. A poll
that comes back from an outage while somebody *is* standing there shows
the newest 32 and advances past the rest, so a recovery is never a burst.
The round trip never happens under `mu_`, one attempt with a two-second
deadline, and deja being down, slow or wrong costs a counted poll and
nothing else. `DEJA_URL` unset leaves the walls blank.

The ring lives in the process, like the rest of the world. Live fan-out
agrees across instances because the placement follows from `seq`, but two
instances that started polling at different times hold different last-32
windows, so what a joiner finds already on the glass depends on which one
answered them. A wall is a mood rather than a log, so that is left alone.

## The room bots

A room chat message that starts with `@bot` (any case, then whitespace or
nothing) is answered by microgpt-serve, posted into the room's
chat as the reserved player id `microgpt` with `bot: true`. The hub makes
the call, not the browser, so every member sees one reply, it replays in
history like any message, and microgpt is asked once per mention.

`RoomBot` (`room_bot.h`) runs one worker thread, so no stream and never
`mu_` waits on microgpt. After the asker's message commits and is pumped,
the mention is refused if the room already has a request in flight
(`busy`), or if the room's bucket (burst 2, one per 10 s) or the hub's
(burst 4, 4/s — microgpt-serve limits each IP to 5 a second, and this
instance is one IP) is empty (`rate_limited`). The prompt is the room's
last 8 messages up to the mention, within 1500 bytes and never dropping
the mention itself: a player's turn is `user` as `<playerId>: <text>` with
any `@bot` stripped, and the bot's own replies are `assistant`. The call
is `POST /microgpt/v1/chat` over `//domains/ai/libs/microgpt_cpp`, one
attempt, 5 s, `max_tokens` 60.

The reply is cut to 500 bytes on a character boundary and appended on the
asker's membership, so an asker who left meanwhile gets nothing posted.
microgpt down, slow, refusing or saying nothing posts nothing either:
every outcome is a `bot_requests{bot="microgpt",result}` count (`ok`,
`empty`, `busy`, `rate_limited`, `unreachable`, `error`) and
`bot_latency_us{bot}`, never an error in chat. `MICROGPT_URL` unset leaves
the bot off, and a mention is only chat.

`/wordchain start end` is answered by mithril the same way, on its own
worker with its own budgets, counted under `bot="mithril"`. The command is two
words of 3 to 8 letters (the longest mithril's dictionary holds),
lowercased; anything else is only chat. The call
is `POST /mithril/v1/wordchain` over `//domains/games/libs/mithril_cpp`,
one attempt, 2 s. The reply is posted as `mithril` and reads
`cold → cord → card → ward → warm`, or `no ladder from cold to hot` (an
unknown word included), or, past 500 bytes, how many rungs it has; its
`roomChat` carries the same ladder as `wordchain`, read back out of the
stored text, so a replay has it too. `MITHRIL_URL` unset leaves it off.

## Game events

Seven events, one JSON line each, written to `GAME_EVENT_LOG_DIR` for the
stats pipeline to read back out of S3: `room_created` (the
surface it chose), `room_joined` (the room's size once the joiner was in
it), `geometry_changed` (the surface it became), `chat_message` (the
room's size when it was said), `game_started` (variant, seats dealt),
`game_finished` (variant, outcome, seats still held) and `room_closed`.
Together they are the shape of an evening — somebody made a room,
somebody else walked in, they reshaped the world they were standing in,
they talked, a table started, the table ended, the last of them left.

Every line carries the room it happened in, which is what makes this a
session rather than seven counters: one room's evening reads back in
order, and what no single line can say — how long a room lasted, how long
a game took, how many tables it got through — is a join away. It is the
one high-cardinality field, for stitching lines together and not for
grouping, and the one that has to be made safe rather than assumed to be:
`RoomTag` reduces anything outside `[A-Za-z0-9_-]`, and every id the hub
mints passes through it unchanged. A room id is also a share link — it
reaches S3 an hour or more later, by which time an emptied room is gone.

No message text, no sphere radius, no player id, no game code. A refused
chat, join or geometry is no event: the counters carry the rejections,
the archive carries what happened. `surface` is `SurfaceKindName`'s
word, the same one the wire and the stored row use. Counters answer "how is the hub
doing right now"; these answer "what was played last March", which
Prometheus drops. `game_events.h` is the vocabulary and
`//domains/platform/libs/event_log` the writer; unset, the hub records
nothing.

Nothing here is visible at the edge. A session opens one socket and every
room, world, table, game and message rides that one connection, so the
access log counts a connection and never a game.

`game_started` is the only place a table's size is recorded while it is
still whole. `game_finished`'s `players` is the seats *still held*, which
for an abandonment is the moment the second-to-last one left — so it
reads 1 for nearly every abandoned game, and is not the table's size.

`room_closed` carries nothing: a room closes empty by definition, and
what it held is the lines before it. Against `room_created`, the
difference over a day is the rooms still open.

The finished line comes from `CommitEntryLocked`, the one place that
knows both that the finish landed and that this instance is what ended
the game. Not from `StageGameOverLocked`, which every instance holding
the room runs off the terminal row; and not after a commit that came back
unavailable, which leaves a live row somebody finishes again. Either
would count one game twice. `room_closed` is the same rule one level up:
the instance that empties a room writes it, and the ones that later read
the row gone drop the room in silence.

It is not the same guarantee, though. A finish is recorded only once its
commit has landed; a close is recorded before the `DeleteRoom` it stages
has flushed. A crash in that window restores the room, and its next
emptying writes a second `room_closed` under the same id. Making it
durable would mean a synchronous delete on the room teardown path, which
is a lot to ask of the hub for an archive line — so a reader counting
rooms should treat a repeated close as the one thing here that can
repeat.

## Ops: rooms in Postgres

What the instances have written, not what they hold in memory: world
presence and voice are never stored. A room's `last_active_at` is stamped
by every write naming it and by each holding instance's heartbeat
(`kRoomHeartbeat`, 1 min); the sweep deletes rooms unstamped for
`kRoomStaleAfter` (1 h), cascading to members, tables and chat. A room's
channel is `room_<room_id>`.

On the host, in the deploy user's home directory (where `deploy.sh` puts the
compose files):

```bash
sudo docker compose -f compose.yaml -f docker-compose.observability.yml \
  exec shared_postgres psql -U games_hub -d games_hub
```

Every room, newest stamp first:

```sql
SELECT r.room_id,
       (SELECT k FROM jsonb_object_keys(r.geometry) k LIMIT 1) AS surface,
       count(DISTINCT m.player_id) FILTER (WHERE m.connected) AS connected,
       count(DISTINCT m.player_id) AS members,
       count(DISTINCT g.game_id) AS tables,
       date_trunc('second', now() - r.last_active_at) AS since_stamp
FROM rooms r
LEFT JOIN room_members m USING (room_id)
LEFT JOIN games g USING (room_id)
GROUP BY r.room_id
ORDER BY r.last_active_at DESC;
```

One room's members, tables and recent chat (`dealt` is false for a table
still waiting for players):

```sql
SELECT player_id, connected, games_played, games_won, total_score
FROM room_members WHERE room_id = 'ABC123' ORDER BY player_id;

SELECT game_id, game, version, state IS NOT NULL AND NOT state ? 'terms' AS dealt,
       jsonb_array_length(roster) AS seats, roster
FROM games WHERE room_id = 'ABC123' ORDER BY game_id;

SELECT message_id, sent_at, player_id, body
FROM room_chat_messages WHERE room_id = 'ABC123'
ORDER BY message_id DESC LIMIT 20;
```

Where a player is seated:

```sql
SELECT m.room_id, m.connected, g.game_id, g.game
FROM room_members m
LEFT JOIN games g ON g.room_id = m.room_id AND g.roster ? m.player_id
WHERE m.player_id = 'bouncy-coral-quokka-x9k2';
```

What the next sweep takes:

```sql
SELECT room_id, last_active_at
FROM rooms WHERE last_active_at < now() - interval '1 hour'
ORDER BY last_active_at;
```

Live credentials:

```sql
SELECT 'tickets' AS kind, count(*) FILTER (WHERE expires_at > now()) AS live, count(*) AS total
FROM tickets
UNION ALL
SELECT 'resume_tokens', count(*) FILTER (WHERE expires_at > now()), count(*)
FROM resume_tokens;
```

Watch a room's wakes (commits, sweeps) from `psql`: `LISTEN room_ABC123;`,
then any statement prints what arrived.

Deleting a room by hand is the sweep's own statement for one room. The
delete cascades; the notify makes every instance holding the room drop
it and tell its players:

```sql
WITH gone AS (DELETE FROM rooms WHERE room_id = 'ABC123' RETURNING room_id)
SELECT pg_notify('room_' || room_id, 'sweep') FROM gone;
```

## The rules

Four-card golf for 2–4 players: each player peeks at two own cards, a
table-wide reveal countdown opens play, a draw is a peek at the pile top,
take-from-discard commits to a slot in one step (the discard top is
public), a knock gives every other player one final turn, an exhausted
draw pile ends the game, three of a kind scores exactly one card, and
non-knocker ties are shared wins (the knocker takes ties alone). The
engine is `libs/cards/golf`'s immutable `GameState`, which also carries
`hideCards` and `removePlayer` for abandoned seats. Castle's rules are
`libs/cards/castle`'s and rummy's `libs/cards/rummy`'s, stated on each
engine's `GameState`.

A rummy table is dealer's choice (`libs/cards/rummy`'s
`TableState`): `startGame` seats it between deals, the dealer's
`chooseVariant` deals, and each deal's end passes the deal to the next
seat. The variants are `7-card` and `10-card` rummy (one engine, dealt
seven or ten) and heads-up `gin` (`GinState`); the view's
`choosing.options` lists the ones that fit the seats. Gin's reckoning —
both hands arranged, the defender's lay-offs, the ending — rides
`lastDeal.gin`. A stored table spells
`7-card` as `basic`, its name before the others, so a rolled-back hub
still reads it. A dealer the room shows as not connected lets any seat deal. Each
deal is a game to the room's stats and the event log, recorded as
`rummy` or `gin`: its end credits the
seat that went out with a win and every seat with a game played. Its
points (what the others still held) ride the view's `lastDeal` and stay
out of the room's running total, which is golf's lower-is-better scale.
The table ends only below two seats, and its `gameEnded` carries the hands
each seat won. Every deal played out goes on the table's `scoreSheet`, and
each standing's `points` is its seat's sum of it.

Rummy's discard pile is public in full (`discardPile`). Outside gin a draw
may take it down to a deeper card (`takeDown`) by playing that card in the
same move: melded with cards from hand, or laid off onto a table meld. The
view does not say which cards could be taken down to; seeing that is the
player's game.

Chess is two seats, the full rules and a Fischer clock
(`libs/chess_play`), one game after another at a table that stays until
a seat leaves, as a rummy table deals on. A game's end is a line on the
view's `scoreSheet`; `startGame` on an ended table starts the next, sides
swapped. `startGame.setupId` selects a server-owned position: `standard`
(the default), `random-kpk`, `kpk-e2`, `kpk-opposition`, `rpr-lucena`, or
`qvr-basic`. Every view carries `availableSetups` and `defaultSetupId`
for the selector; once started it also carries the selected ID and
display name. The first
White seat is random; later games swap sides. The setup comes from
`SetChessOpener`, which tests fix. Moves are UCI, checked against the
view's `legalMoves`. Checkmate, stalemate,
insufficient material, fifty moves and threefold repetition end a game
unclaimed; either seat may resign at any time; a leaver loses by
abandonment and the table closes (phase `closed`); a leave between
games closes it and scores nothing. `startGame` names the clock (30–1800 s, 0–30 s increment,
3+2 absent). A side out of time loses — or draws, when the other side
has only its king. Time is `SetClock`'s, absl::Now unless a test fixes
it. A move that arrives after its mover's time ran out is not played:
the game ends on time; so does a leave that finds the mover's time gone.
The time a move is charged at is read under the hub's lock, so waiting on
it costs nobody, and no turn starts before the one it follows. Nobody
moving is `SweepClocksOnce`'s, every 250 ms on each instance
(`StartClocks`, from main): a flag is a conditional commit like a
move, so of several instances holding the room one lands it and the rest
rebase onto it. Each flag takes the lock on its own, and one the store
could not take waits `kFlagRetry` before the next try, so an outage
stalls the hub for one commit at a time rather than every tick. The row
stores wall-clock epoch milliseconds, which every instance reads against
its own clock: instances must agree on the time, as NTP has them. A table's one player may seat a bot in the other chair
(`addBot`, an Elo of 1320 to 3190): Stockfish on `chess_engine`,
reached at `CHESS_ENGINE_URL`. Its seat's id is `stockfish@<elo>`, which no
minted id can be, and the view marks it `bot`. Stockfish's
`UCI_LimitStrength` sandbags too hard for playable mates, so the named Elo
only sizes think time — the engine is asked at full strength.
`PlayEngineBotsOnce`, every 100 ms on each instance, asks each game's
engine (`kEngineBots`) for the move of every bot with one to make, without
the hub's lock — a chess bot thinking for
`ChessBotStrengthThinkMs` of the seat (UI tiers 50–4000 ms, values between
them interpolate), capped by the side to move's remaining time less a
small reserve; a near-flag seat still asks the engine's 10 ms minimum —
and plays the answer through the move's own commit only if the game is
still where it was asked. Ask, answer, and elapsed time are logged. An
engine that fails, or answers what the game refuses, is asked again after
`kEngineBotRetry`, the bot's clock running meanwhile. A bot holds no table alone: its player leaving a table
not yet started takes it, and a game against it counts for the player, the
bot being no member.
Each game's end credits the winner a
win and both seats a game, a leaver included; a draw credits no win.
Every instance holding the table sends a game's `gameEnded` once, after
the views that show it, however it learned of the end.
The view carries each side's time as of when it was built, and the
client runs the side to move's down from there.

A table's one seat may post a `challenge` before anyone joins: a
setup and clock, absent fields taking `startGame`'s defaults. The view
carries them as `terms`, and the room's `GameSummary.terms` lists them
as one line ("Standard starting position · 3+2"); posting again replaces
them. The seat that fills the table — a join, or `addBot` — starts the
game on them, as its own `startGame` right after the seat commits. The
terms ride the row's `state` column, NULL until the start otherwise, as
`{"terms":{...}}`, so a sibling reads them back and starts the game the
same way; the started row is the engine's alone. Terms are the poster's:
a leave from a waiting table clears them. A start that fails (the
opener refusing, an outage) is the filler's refusal and leaves the table
full and waiting on its terms, for a `startGame`.

Any member at no table may `watch` a chess table in its room, in any
phase. The answer is a `gameState`; from then on the watcher hears
every `gameState` and `gameEnded` the seats do, a sibling's commits
re-projected here included, and no `turnChanged`. A watcher's moves are
refused: it holds no seat. Watching another table switches to it;
`createGame`, `joinGame`, `leaveGame` (acked with `gameLeft`), leaving the
room, a sibling dropping the member, and a closed socket each end it, and a
resume does not restore it. A table that ends hands its watchers the
closed view, as it does its seats; one erased without that (deleted
before it started, here or on a sibling) hands them `gameLeft`. Watchers
live on the table's local entry (`GameEntry::watchers`), never in a row,
so no watcher count can reach `GameSummary` truthfully across instances.

A room keeps its finished chess games. The commit that ends a
game archives it in the same statement (`chess_games`, under an archive
id of its own, keyed so the later commits that still carry the ended game
add nothing), marked with whether the room was published then; the
archive dies with the room. Any member asks for `history` — the newest
100, without moves — and `review`s one by its archive id, or by its table
code and line on that table's score sheet (the newest such game, since a
code is minted again once its table is gone): the moves in UCI and SAN,
every position as FEN, and the game as PGN (`chess_play/pgn.h`,
round-tripped through `chess_cpp`'s reader, the parser one_d4's worker
indexes with).

Any member starts a round robin (`createRoundRobin`): 3 to 8 of the
room's members, on a challenge's terms, paired in Berger order from the
order entered (`round_robin.h`). A room runs them side by side, at most
16 over its life (`kMaxRoundRobinsPerRoom`, counted by the instance that
takes the command). Its creator moderates: `forfeit` scores a
pairing still to play, and at no table, as an unplayed win, and `withdraw` voids an
entrant's pairings still to play and keeps what they scored (not while
they sit at a pairing's table, and a table waiting on them is filled by
no one); while the
creator is out of the room, any entrant in it moderates what they aren't
party to. An entrant plays a
pairing with `playRoundRobin`: a table tagged with it, waiting on the round
robin's terms, that only the opponent can fill, starting on the pairing's
colours when they sit, and playing that one game (no next game, bot or
other terms); its view names the round robin (`ChessView.roundRobinId`), so a
client offers none of those there. Its first game's archive row is the pairing's result, over a
forfeit and over a racing table's later game; the instance that ended it
re-reads the room's round robin games, and siblings get them by wake. Every member
hears `roundRobin` (the crosstable: pairings, withdrawals and standings by
points, Sonneborn-Berger, then head-to-head) whenever one changes, a
sibling's change by wake; any member asks for the room's with
`roundRobins`.

A room's round robins are rows of `chess_events`: what each
event's creator fixed and moderates (entrants, terms, pairings, forfeits,
withdrawals), committed on the hub's optimistic version with the room's
NOTIFY in the same statement, and dying with the room. A table playing a
pairing carries it from its insert (`games.event_id`, `games.pairing`),
and the statement that archives the table's first game copies it onto the
archive row with the winner, so an event's played results are its tagged
rows in `chess_games`: the score sheets themselves, written by the commits
that ended them, and read without restoring a game. A rematch on the
table is history, not the pairing's. Instances racing to open a pairing's
table can each play it; the store lists every such game and the hub
decides which counts.

Any member may `publish` the room's games, or withdraw them; every member
hears `published`, with who did it when the instance knows (a sibling's
relay, read off the row, does not). A game that ends while its room is
published is copied by the same statement to the public feed
(`published_chess_games`), which names no room — a room code is all it
takes to join a room and read its private games — and outlives the room;
the heartbeat sweeps it after 30 days (`kPublishedChessKept`).
Withdrawing keeps the next games private; those already out stay out,
since anything could have read them. The instance that ends a published
game also asks one_d4 (`ONE_D4_URL`, `POST /v1/index`) to index each human
player's month from the feed (and the month before, in a month's first
minute), through `one_d4::IndexQueue` on a thread of its own, so nothing
on the hub's lock waits on it. Best effort: one attempt, duplicates
folded, and an ask that fails waits for the player's next game or an
index asked for on 1d4. The feed is
`GET /games/v2/chess.pgn?after=<archive id>`, no ticket: 100 games at a
time in archive order. Each game's `[Site]` is its own URL by archive id,
which is what an indexer keys a game on, and `[UTCDate]`/`[UTCTime]` say
when it ended. Archive ids are taken before commit, so a game can land
behind one already read: a reader that rereads a little and dedupes on
`[Site]` misses none. It shares the unary rate limit with session mints
(aura's limiter keys on the client, not the route).
`GET /games/v2/chess/<archive id>` answers one game of the feed as a
review, for the page `[Site]` names; any other id is `ChessGameNotFound`,
including a game that ended private. one_d4_worker
indexes it as the `MUCHQ_COM` platform, by player id.

### Pong

Two seats play one game after another on `libs/pong`, as a chess table
does: a seat's misses cost it a life, three and the game is the other's,
and the table waits for either seat's `startGame` to play the next. The
variant is `startGame`'s: `smallcat`, the flat court of smallcat.dog
side on, or `3d`, the tunnel seen from behind your own paddle. A leave
abandons a game in play to the other seat and closes the table; between
games it scores nothing. Each game's end credits the room's stats as
chess's does, and `gameEnded` follows the views once per game. A table's
one player may seat smallcat's own opponent (`addBot`, level 1 to 3,
seat id `smallcat@<level>`), which leaves with them. Watching is
chess's.

Pong is the hub's one real-time game, so its state is split. The row
holds the score — lives, points and the sheet (`pong::Table`) — and
commits like any game's moves, a point at a time. The rally, ball and
paddles between serve and miss, is motion no row holds: it runs in
memory on one instance, `TickPongOnce` at 60 Hz (`StartPongTicks`, from
main), and reaches the seats and watchers as `frame`s every other tick,
delivered coalescing per table so a slow reader keeps only the newest.
Which instance runs it is settled by the commits: the one that commits
the table — its start, a point, the next game — runs the rally, and one
that adopts a row another instance committed (a point's own commit
rebasing included) lets it go. A seat's `paddle` takes up a table in play
that nothing here runs and no other instance has committed since this one
loaded it, from a serve: that is how a rally resumes after a restart.
Frame ticks count on from the clock's whenever a rally is taken up, so
they never run backwards across instances. A point the store could not
take is played again.

Pong has round robins on chess's terms, on its own envelope: a
pong round robin names a variant instead of a clock, each pairing names
its winner (pong has no draws), and each game's moves serve and list only
their own game's round robins, refusing any other's. The row is chess's
`chess_events` row with `"game":"pong"` and the variant in its body. A
pairing's table starts on the round robin's variant when its second seat
fills and plays that one game, with no next game or bot; the game is the
pairing's result off the table's own row (`AddRoundRobinTableGames`), read
back as chess reads its archive, so the commit that ends the game is the
one that scores the pairing.

A `paddle` names where the seat wants its paddle's centre; the paddle
chases it at the court's `playerSpeed` a tick and stays on its end. It is
the one command that follows the pointer, so it draws from its own budget
(`paddle_refill_per_sec` 60, `paddle_burst` 120), and with no game in play
it is dropped rather than refused. A seat on an instance that has seen
another commit the table since loading it steers nothing: taking the
rally up there would run a second one, scoring the paddle that cannot move
here.

### Go

Two seats play one game after another on `libs/go`, as a chess table
does: 9, 13 or 19 lines (`startGame.size`, 19 unnamed), komi to White
(6.5 unnamed), and a Fischer clock (ten minutes and five seconds
unnamed) that the clock sweep flags as it does chess's. The first game's
Black is the table's creator; each next game swaps colours. Captures, no
suicide, simple ko. Two passes in a row open the scoring: either seat
marks groups dead (`markDead`, a toggle that withdraws both acceptances)
and accepts (`accept`); the second acceptance ends the game on
Tromp-Taylor area with the dead stones counted as empty, an even score a
draw. The seat on turn may instead play on, which drops the marks; its
clock runs throughout. Either seat may resign; a leave abandons a game in
play and closes the table. The view is one for everyone: the board as
rows of `.`, `b` and `w`, captures, the last move, both clocks, the dead
stones and, while scoring, who accepts and the count so far, and the
result with the count once a game ends on the score. Watching is
chess's, and so is a `challenge`: a lone seat posts a board, komi and
clock, refused as posted when no game could open on them, listed as
"9×9 · komi 5.5 · 1+0" and stored as
`{"terms":{"size","komi","initialMs","incrementMs"}}`. Round robins are
chess's too, on go's terms: a pairing's table waits on them, starts when
its second seat fills with the pairing's Black on move, and its one game,
off the table's own sheet as pong's is, is the pairing's result (an even
count a draw). Its body names `"game":"go"` beside those terms. A lone
seat may seat GNU Go (`addBot`, a level of 1 to 10; `gnugo@<level>`, the
view marking it `bot`), as chess's Stockfish is seated: asked with the
board, komi and every move as GTP vertices, it answers a vertex, `pass`
or `resign`. In the scoring it is asked which stones are dead (their
vertices, space separated), marks them so as near as whole groups allow,
and accepts; a mark withdraws its acceptance, so it is asked again. Without a go engine set the hub
seats none: GNU Go is on `go_engine`, reached at `GO_ENGINE_URL`. A
finished game is archived as chess's is, in the same statement and table
(`chess_games`, `kind` `go`), and any member asks for `history`: the
newest 100, each with its SGF record (`libs/go`'s `ToSgf`). A go game is
never published and never tagged with its round robin, which reads its
tables instead; go has no public feed.

### Spades

Spades, on `libs/cards/spades`, at two to four seats in join
order. `startGame` names the mode: `partners` seats four, partners across
(seats 0 and 2 are team 0); `cutthroat` seats two to four, every seat a
team of one. Unnamed, four seats play partners and fewer cutthroat. Two
seats are dealt thirteen each and the rest stay out; three, seventeen each
without the two of clubs; four, thirteen each. The view's `handSize` is
the deal and the highest bid. Each hand is bid round the table from the
dealer's left (0 is nil) and played out trick by trick; a play names its
card, and one the hand lacks is the stale-view refusal. A hand played out
is scored and kept — `phase` `scored` — until any seat sends `deal`; the
deal passes left. A team at 500 or more, or at −200 or less, at a hand's
end ends the game on the highest score, a tie for it playing on (`won`, a
`gameEnded` with the winning team's seats), and the next `deal` starts a
new game, scores and bags at nothing. A game is recorded as `spades` and
credits every seat played, the winning team's won. A leave closes the
table: a game in play is abandoned, played by every seat and won by
nobody.

### Wordchain

A word ladder race (`//domains/games/libs/wordchain_race`): two to four
seats climb the same puzzle, each on their own ladder, against one clock —
from the start word to the target, one letter at a time, every rung a
word. `startGame` names the letters (3 to 5, default 4) and seconds (60 to
600, default 180). The puzzle is picked from the hub's shuffle, never the
starter's say: its start and target are SCOWL's common words, and its par
is the fewest words a ladder can hold, both ends included. A `play` is
refused in band unless its word is in the race dictionary, differs by one
letter from the runner's last word, and is new to their ladder. `retract`
takes the last word back until the runner finishes. The race dictionary and
the common words are built into the binary with SCOWL's copyright
(`wordchain_race:lexicon`). In matchmaking and invite races, the first
runner to reach the target wins immediately, regardless of their step count.
Both players can see the result and agree to another race with the same seats.
In a regular room race, the fewest steps wins, the earlier finish breaks a
tie, and a finish on par ends the race at once. The clock is
the sweep's like any clocked game's, but a race has nobody to move: the
flag falls on its first seat, which `Flag` ignores. A leave keeps the leaver's ladder and finish in the
race; with fewer than two seats left the table closes, its race in play
ending by leave and won by its best finisher, if any. A race is recorded as
`wordchain` and credits every runner played, each winner won.

Between races nobody starts the next one alone. The first `startGame` asks,
picking the puzzle, and the view carries `nextRace`: who asked, the letters
and seconds, who is in and out, and a deadline 30 s on. Another seat's
`startGame` agrees to it, whatever letters it names; `declineRace` is not
now, or, from the asker, withdraws it. Once every seat has answered, or at
the deadline with silence declining, two or more in start the race on a 3 s
countdown, and the rest keep their seats and sit it out, credited nothing.
Fewer than two in, or anyone leaving, ends the invitation. An app older than
`nextRace` asks and agrees with the same `startGame`.

Races and the single-player graph share a filtered ENABLE dictionary. The
exclusions cover archaic or obsolete variants and individually verified
inflections of those variants. Both lists are checked against ENABLE and
the puzzle endpoints in CI. [Dictionary sources and review criteria](../../libs/wordchain_race/DICTIONARY.md)

Once a race is over, the view carries `solution`: the shortest ladder the
puzzle was picked on, start and target included. It is withheld while the
race runs, since it would show the way, and absent for a race stored
before puzzles kept their ladder.

A lone seat's `startGame` races alone for practice, on the same puzzles,
clock and lists, and the view says `practice`. Practice records nothing:
no game event, no stats, no wins. The lobby lists the table as waiting,
and a join ends the practice race and returns the table to waiting for a
real one. The practiser's leave closes it.

A `seek` is a quick race: one opponent, found in the public pool room
`quick-wordchain`, which no room code reaches and which has no chat. From
no room, the seeker enters the pool and takes the second seat of the oldest
live seek whose letters agree (either may say any; an any seek races the
joiner's), or opens a seek of their own. A seek's table holds the seek as
its terms and seats two; it waits for its second seat, never practising,
and once filled starts by itself on a 3 s countdown, the race's clock
running from the start. Each seek carries a 90 s deadline the hub sets;
the clock sweep marks one past it `expired` in the view, and an expired
seek is never matched. The seeker keeps the seat, and a `seek` from it
looks again on a fresh deadline. Leaving the room cancels it.

`createInviteRace` opens the same two-player race in a room with a code.
The second seat joins with `joinGame` and starts the same countdown.
The invite stays open while its host keeps the seat.

Every seek ends once, on `quick_seeks{outcome}`: `matched` (a match ends
two, the waiter's and the finder's), `expired`, or `withdrawn` (left before
either). `quick_seek_wait_ms{outcome}` sums the wait of the matched and the
withdrawn since each last looked, so a mean wait is the ratio of the two
rates; an expiry always waits 90 s. No alert reads them: in thin traffic
most seeks going unmatched is the expected state, not an outage.

## Redaction

Each game's view is its adapter's `ViewOf` (`<game>_adapter.cc`), built per
recipient by `StageViews` (adapters.cc). A castle table redacts own hand
faces (everyone's once the game ends), every face-up row, face-down rows as
counts. A rummy table: own hand faces (everyone's once the deal ends, and
between deals), other hands as counts, the stock as a count; the melds, the
discard's top and the card taken from it this turn are public, and a stock
draw's `lastMove` names no card. A spades seat sees its own hand and
everyone else's as a count. A wordchain runner sees its own ladder and
everyone else's as a count until the race is over. A chess, pong or go table hides nothing: one view
serves both seats and every watcher (`kWatchable`).

A golf view carries own card faces only at the viewer's peeked indexes, the
drawn card only to its holder, other hands always null slots, scores only
at game end. Room state carries lobby-safe summaries only.

## A game's adapter

Everything the hub knows of one game is its `Adapter<Engine>`
(`<game>_adapter.{h,cc}`): its envelope's unions and counter
series, its kind's word (`kName`: the wire's, the store's and the event
log's), phase and turn, stats, views and their envelopes, how its move
union decodes into the hub's actions, how a table opens, how its engine
is stored (`Serialize`/`Deserialize`), and which shared machinery it
opts into (`kCapabilities`: watching, next games, round robins,
openings, clocks, engine bots, rallies, the public feed, challenges).
`adapters.h` holds every engine in `HostedState` to the hooks, so a game
missing one does not build, and the hub and both stores dispatch on the
adapter rather than on the kind. A new game is its engine, its smithy
envelope, a `HostedState`/`GameKind` entry, and its adapter; then the
game lists downstream (stats `hubVariants`, deja `VARIANTS`,
prom_proxy's games_hub tiles), which `otel_contract` holds to the
adapters, and `adapters_test`'s `EveryGame` opens and round-trips it.
Machinery only one game has yet (chess's engine bots and feed; pong's
rallies) is typed on that game's engine through `EngineWith`, which fails
to build once a second game opts in. The clock sweep is every clocked
game's: it visits each table whose adapter opts into `kClocked`
(`FlagDue`, `ClockRunning`) and flags it through that adapter's `Flag`.

## Notes

- Persistence rides `GAMES_HUB_DB_URL`: credentials (`PgTicketVault`,
  hashed at rest, spend = single-row `DELETE ... RETURNING`), rooms, membership stats and live games
  (`PgHubStore` — rooms and members staged under the hub lock and applied
  FIFO by one writer; game commits conditional on a version counter), and
  chat (`PgChatStore`). A deploy keeps games: players resume by token into
  their seat. The database is every game's authority; each commit's
  NOTIFY wakes the other instances holding the room. Unset is
  all-in-memory — dev mode and the test harness.
- A resume token is the player: a dial with it takes the seat from a wire
  the hub still holds open (a phone's socket whose close never arrived),
  kicking that wire (opal ADR-0022's `Kick`, 250 ms grace) so the dial
  resumes the seat. The kicked wire closes with code 4001 "superseded",
  which tells a client still holding it (another tab of the same player)
  not to redial.
  `SeatConflict` is left for a kicked wire still unwinding past the
  admission deadline; the client keeps its token and dials again.
- Player ids are whimsical (`bouncy-coral-quokka-x9k2`) and double as
  display names. Room and game ids
  are 6-char uppercase codes that ride in permalinks.
- Observability: unary requests ride the shared aura chain; the
  stream side counts admissions, live sessions, disconnects, grace
  expiries, and the command/event flow (`hub_*` for the room layer —
  sessions, seats, refusals, its own commands and events — each game's
  adapter's `<game>_*` series, `lobby_*` and `voice_*` for each tenant's
  envelope, `chat_*` for chat). The tape rides the lobby's prefix: `lobby_tape_polls{result}`,
  `lobby_tape_splats`, and the `lobby_tape_poller_active` gauge, which is
  1 exactly while a glasshouse is occupied.
- `ALLOWED_ORIGINS` unset admits all origins (local dev); production
  sets the allowlist.
- Deployed behind Caddy at `/games/v2/*` (`deploy/consolidated`); the
  muchq.com games and thoughts UIs' only backend. No game has a route of
  its own: all ride the one play stream, and the origin
  gate is per connection, not per game.
