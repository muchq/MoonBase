#ifndef DOMAINS_GAMES_APIS_GAMES_HUB_HUB_H
#define DOMAINS_GAMES_APIS_GAMES_HUB_HUB_H

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "absl/time/clock.h"
#include "absl/time/time.h"
#include "domains/ai/libs/deja_cpp/client.h"
#include "domains/games/apis/games_hub/adapters.h"
#include "domains/games/apis/games_hub/chat_store.h"
#include "domains/games/apis/games_hub/chess_bots.h"
#include "domains/games/apis/games_hub/client_tag.h"
#include "domains/games/apis/games_hub/game_events.h"
#include "domains/games/apis/games_hub/go_bots.h"
#include "domains/games/apis/games_hub/hosted_game.h"
#include "domains/games/apis/games_hub/hub_metrics.h"
#include "domains/games/apis/games_hub/hub_store.h"
#include "domains/games/apis/games_hub/id_generator.h"
#include "domains/games/apis/games_hub/move_coalescing.h"
#include "domains/games/apis/games_hub/rate_limiter.h"
#include "domains/games/apis/games_hub/room_bot.h"
#include "domains/games/apis/games_hub/ticket_vault.h"
#include "domains/games/apis/games_hub/voice.h"
#include "domains/games/apis/games_hub/wordchain.h"
#include "domains/games/apis/games_hub/world.h"
#include "domains/games/libs/cards/dealer.h"
#include "domains/games/libs/chess_play/game_state.h"
#include "domains/games/libs/chess_play/table.h"
#include "domains/games/libs/one_d4_cpp/index_queue.h"
#include "domains/games/libs/pong/rally.h"
#include "domains/games/libs/pong/table.h"
#include "domains/platform/libs/futility/otel/metrics.h"
#include "domains/platform/libs/pg/listener.h"
#include "moonbase/games/server.h"
#include "opal/server/session_registry.h"

namespace games_hub {

/// Scheduling seams for the race tests, unset in production. A hook runs
/// on the hub's thread and must not call into the hub; each says whether
/// it holds mu_.
struct HubTestHooks {
  /// Outside mu_, on the close path, after the world entry is gone and
  /// playerLeft has fanned out, before the seat parks for a resume to
  /// reclaim.
  std::function<void(const std::string& player_id)> before_seat_release;
  /// Outside mu_, on the close path, right after the seat parks: where a
  /// resume can take it back while the old session is still unwinding.
  std::function<void(const std::string& player_id)> after_seat_release;
  /// Under mu_, after a lobby command's world deliveries have gone to the
  /// registry, before the lock is released.
  std::function<void()> after_world_sent;
  /// For each event as it goes to the registry, with the delivery class
  /// it rides. Under mu_ for the world's and voice's deliveries.
  std::function<void(const std::string& to, const moonbase::games::GameEvents& event,
                     const opal::server::DeliveryClass& delivery)>
      on_send;
};

/// GamesHub is the room hub: seat admission, rooms, chat, the lobby and the
/// game layer, behind GamesHubHandler::Play. A room hosts tables of any
/// game, each a member of the stream's unions with its own per-viewer view
/// and its own Adapter (adapters.h). Each tenant's envelope counts on its
/// own series (each game adapter's, lobby_, voice_); the room layer's own
/// are hub_*.
///
/// The lobby member is the World (world.h) keyed by the session's room:
/// a roomed session stands in its room's world, an unroomed one in the
/// plaza's. Presence is the socket — a close leaves the world at once
/// while the seat parks for grace — and the room: joining, creating, or
/// leaving a room leaves whatever world the session stood in, and the
/// client joins the new one. The world lives under mu_ with the rooms,
/// and its deliveries go to the registry under mu_ too — the registry
/// only queues — so a joiner's snapshot is out before any later command
/// can change what it shows, and a leave that races a join lands behind
/// the snapshot that lists the leaver. One SessionRegistry
/// keyed by playerId carries all fan-out (async delivery — no writer
/// threads); rooms are a mutex'd map, membership marked disconnected
/// during ADR-0020 grace and reaped by on_expired — with one boot-time
/// grace for restored members no session ever reclaims (#1295), since
/// the registry that died with the old process took their timers.
///
/// Redaction discipline: every game broadcast is staged per recipient
/// (StageGameViewsLocked, JoinedEventLocked) with views built by each
/// game's Adapter::ViewOf — per-viewer state (golf's own peeks and held
/// draw, castle's, rummy's and spades' own hand faces) has exactly one
/// place per game to land and no identical-bytes path can leak it.
///
/// Chat observability: chat_appends{result}, chat_rows_delivered,
/// chat_catch_up_drains (one per drain, empty drains included, so
/// rate(rows)/rate(drains) is how far behind a wake found this instance —
/// the lag signal), chat_history_replays, and chat_failures{stage}. Counts
/// and stages only: room ids, player ids, and message text never reach a
/// metric name or label, and the e2e suite sweeps for exactly that.
///
/// With a store attached, instances are interchangeable:
/// the database is every game's authority. A move loads nothing extra —
/// the local entry mirrors the stored row — but its result only counts
/// once the conditional commit lands; a miss rebases the entry from the
/// stored truth and retries the transition. Each commit's NOTIFY wakes
/// the other instances holding that room; a woken instance re-reads the
/// rows and re-projects views for its local players (redaction stays
/// local — only wake-ups cross the wire). Rooms and members ride the
/// async write-through (single writer per row, nothing to
/// conflict with), with notify riders so remote rosters converge. Chat
/// commits to its own ChatStore before it is echoed, so a message its
/// sender sees is a message that was stored; remote appends reach local
/// members through PumpChat on the room's chat wake, and joiners get
/// SendChatHistory.
/// The room a wordchain seek waits in: public, and no room code reaches it.
inline constexpr std::string_view kQuickRoomId = "quick-wordchain";
/// How long after the sweep first sees a matched pool table still waiting
/// it starts the table itself: the joining instance, which starts it at
/// once, is gone.
inline constexpr int64_t kQuickStartOverdueMs = 5'000;

class GamesHub final {
 public:
  using Registry = opal::server::SessionRegistry<moonbase::games::GameEvents>;

  /// Takes one game event: the moment it happened, and the line
  /// (game_events.h) that records it. The time is handed over rather
  /// than read again downstream, so the file an event rolls into and
  /// the timestamp inside it can never disagree.
  using EventWriter = std::function<void(absl::Time when, std::string_view line)>;

  /// One counter series, name and exact attributes (hub_metrics.h).
  using CounterSeries = games_hub::CounterSeries;

  /// Every counter series this hub baselines at construction, listing
  /// each label value its emit sites actually use — every counter this
  /// hub emits is on it, with no carve-outs (#1384, #1327).
  ///
  /// The label values are here rather than inferred because a series is
  /// name *and* attributes: declaring a bare `chat_appends` when every emit
  /// site writes `chat_appends{result=...}` baselines an orphan nothing ever
  /// increments, and leaves the three real series to be born carrying their
  /// first event's value — which is the bug (#1323), not a fix for it.
  ///
  /// hub_commands{command} and hub_events{event} take the case names of
  /// games.smithy's stream unions, and each game's <game>_commands and
  /// <game>_events those of its envelope's, listed in its adapter — so
  /// those blocks are a copy of the model. The *SeriesMatchTheModelUnions
  /// tests parse the .smithy files and fail on any drift, in either
  /// direction — that is what makes a hand-kept copy tolerable.
  ///
  /// hub_rejections carries the bounded `kind` (see RejectKind), never
  /// the free-text reason: the reason strings are ~30 literals spread across
  /// this file and the cards engine, exactly the label set that rots.
  ///
  /// Exposed so the tests can assert the emit sites declare nothing this list
  /// does not name.
  static const std::vector<CounterSeries>& DeclaredCounterSeries();

  /// A session minted for `tag`'s client: GetSession is a unary request,
  /// and this hub's recorder counts it.
  void CountSessionMint(const ClientTag& tag);

  /// Every rooms/members/games mutation goes through HubStore. A null
  /// argument selects MemoryHubStore (main's no-database mode); PostgreSQL
  /// callers inject PgHubStore. Call RestoreFromStore before serving to
  /// rebuild rooms, members, and games.
  ///
  /// Chat has its own store because its write path shares nothing with
  /// the others. A null chat_store selects a MemoryChatStore authorized
  /// through WithMember below: process-local, so it neither survives a
  /// restart nor reaches another instance. A
  /// PgChatStore passed here authorizes against room_members in its own
  /// transaction and needs nothing from this handler.
  /// `limits` are the per-session stream budgets; the defaults
  /// serve production and tests inject extremes to pin the behavior.
  explicit GamesHub(std::shared_ptr<TicketVault> vault,
                   std::shared_ptr<cards::Dealer> dealer = std::make_shared<cards::Dealer>(),
                   std::shared_ptr<IdGenerator> ids = std::make_shared<WhimsicalIdGenerator>(),
                   std::chrono::seconds grace_period = std::chrono::minutes(5),
                   std::shared_ptr<futility::otel::MetricsRecorder> metrics = nullptr,
                   std::shared_ptr<HubStore> store = nullptr,
                   std::shared_ptr<ChatStore> chat_store = nullptr, RateLimits limits = {},
                   HubTestHooks hooks = {});

  /// Joins the boot reaper before the members it walks are torn down.
  ~GamesHub();

  /// Runs `action` while mu_ holds (room_id, player_id) to be a current
  /// member, or returns false without running it. Membership cannot
  /// change while the action runs, which is what lets a caller act on a
  /// seat it just checked instead of one that may already be gone.
  ///
  /// Nothing about this is chat-specific; chat is only its first caller.
  ///
  /// Callers must not already hold mu_ — it is not recursive, so calling
  /// this from under the lock deadlocks rather than blocking. That is
  /// why the chat path resolves the room, drops the lock, and lets the
  /// store re-take it through here.
  bool WithMember(const std::string& room_id, const std::string& player_id,
                  const MemberAction& action);

  /// A session's one stream, every game's and the room's, on
  /// GamesHubHandler::Play's signature: spend the ticket, admit the seat,
  /// sessionReady and the room resync, then commands until the socket
  /// closes.
  opal::eventstream::StreamTask Play(moonbase::games::PlayInput input,
                                     moonbase::games::PlayAsyncServerStream& stream);

  /// For main's SIGTERM path: Drain, then transport Stop.
  Registry& registry() { return registry_; }

  /// Readers the world's move coalescing tracks; for tests.
  std::size_t MoveCoalescingReaders() {
    const std::lock_guard<std::mutex> lock(mu_);
    return move_coalescing_.readers();
  }

  /// Boot-time restore of the store's snapshot: rooms, members (presence
  /// seeded from their rows), and games. Call before the
  /// transport serves. Undecodable rows were already dropped (loudly) by
  /// the store — an error here means the snapshot couldn't be read, or
  /// restore already ran.
  absl::Status RestoreFromStore();

  /// Wires the fan-out's LISTEN side: subscribes every
  /// room the hub holds and follows rooms as they come and go. Call
  /// after RestoreFromStore, before serving, with a listener whose
  /// callback forwards to OnNotify. The caller owns the listener and
  /// must detach (attach nullptr) before destroying either object.
  void AttachListener(pg::Listener* listener);

  /// The listener callback target; runs on the listener's thread. A
  /// wake-up for a held room re-reads its rows and re-projects views to
  /// local players; payloads carrying our own instance id are skipped
  /// (locals already heard the local fan-out). Chat wake-ups instead run
  /// the chat pump — including our own, which the cursor makes idempotent
  /// and which closes the ambiguous-commit path (an append whose
  /// connection died after COMMIT still reaches everyone).
  void OnNotify(const std::string& channel, const std::string& payload);

  /// The listener's channel-active target; runs on the listener's
  /// thread. Fired on first LISTEN and again after every reconnect's
  /// re-LISTEN — the "you may have missed notifications" signal.
  /// Chat channels pump from the cursor; room channels catch up with a
  /// re-read (#1276) but only re-project when rows actually moved, so a
  /// reconnect across many rooms does not flood session queues.
  void OnChannelActive(const std::string& channel);
  /// Off-lock room reads a catch-up tries before it reads under the lock.
  static constexpr int kCatchUpReadAttempts = 3;

  /// Wires deja's tape onto the glasshouse walls and
  /// starts polling for it. The hub is deja's second consumer and the
  /// tape is world state it owns: it polls, dedupes, picks the splat
  /// point, and fans out; no browser ever talks to deja. Call before
  /// serving. The thread is PollTapeOnce on a one-to-two-second jittered
  /// tick, and with no glasshouse occupied it reaches no network at all.
  /// A second call changes nothing — the running thread reads the client
  /// without a lock, so it is not swapped underneath.
  void StartTapePolling(std::shared_ptr<deja::Client> tape);

  /// Where finished games are recorded for the stats pipeline:
  /// one line per game that ended, written under mu_ on the finishing
  /// instance only. Unset — the default, and what every test that does
  /// not care gets — writes nothing at all; main sets it when
  /// GAME_EVENT_LOG_DIR names a directory. Call before serving.
  ///
  /// A line sink rather than the event struct, so a test sees the text
  /// that would ship rather than an intermediate nobody archives.
  void SetEventWriter(EventWriter writer);

  /// The ICE servers every voice roster hands a joiner. Call
  /// before serving; none leaves browsers to their host candidates.
  void SetIceServers(std::vector<moonbase::games::IceServer> servers);

  /// Starts the room bot: "@bot" mentions in room chat are
  /// answered by microgpt through `client`. main starts it when
  /// MICROGPT_URL is set; unstarted, a mention is ordinary chat. Call
  /// once, before serving.
  void StartRoomBot(std::shared_ptr<microgpt::Client> client, BotLimits limits = {});

  /// Starts the wordchain bot: "/wordchain start end" in room chat is
  /// answered by mithril through `client`. main starts it when MITHRIL_URL
  /// is set; unstarted, the command is ordinary chat. Call once, before
  /// serving.
  void StartWordchain(std::shared_ptr<mithril::Client> client, BotLimits limits = {});

  /// Starts the room heartbeat: StampHeldRooms then SweepStaleRooms every
  /// `interval` until the hub is destroyed. main starts it when rooms persist; without a
  /// store there is no fleet and nothing to vouch to. A second call
  /// changes nothing.
  void StartRoomHeartbeat(std::chrono::milliseconds interval = kRoomHeartbeat);

  /// Vouches for every room this instance holds a seat in, live or parked
  /// within its grace, with one TouchRooms write. A room this instance
  /// only knows from rows — a crashed instance's ghost among them — is
  /// not stamped, so its last_active_at ages toward the sweep.
  void StampHeldRooms();

  /// Deletes the rooms no instance has stamped for kRoomStaleAfter — the
  /// ones only a crashed instance held — and the published chess games
  /// older than kPublishedChessKept. Every instance sweeps; the deletes
  /// are idempotent, and the room sweep's wake drops each swept room
  /// wherever it is still held.
  void SweepStaleRooms();

  /// How long a published chess game stays in the public feed.
  static constexpr std::chrono::hours kPublishedChessKept{30 * 24};

  /// How often the heartbeat stamps and sweeps.
  static constexpr std::chrono::milliseconds kRoomHeartbeat{60000};
  /// How long a room may go unstamped before the sweep takes it: sixty
  /// missed heartbeats, so an instance has to be gone, not just slow.
  static constexpr std::chrono::milliseconds kRoomStaleAfter = 60 * kRoomHeartbeat;

  /// The client without the thread, for tests that drive PollTapeOnce
  /// themselves so no assertion waits on a clock.
  void AttachTape(std::shared_ptr<deja::Client> tape);

  /// One poll cycle. Returns whether deja was asked at all: false means
  /// nobody is standing in a glasshouse, and not a byte left the process.
  ///
  /// Called from the poll thread, or from a test, but from exactly one at
  /// a time — it owns tape_seq_ and the priming flag without a lock. mu_
  /// is taken twice and held across neither the round trip nor the
  /// decode, the same rule CatchUpRoom follows: deja slow, deja down, or
  /// deja talking nonsense must not reach the hub's lock or a socket.
  bool PollTapeOnce();

  /// Where a chess table starts, asked once per game at startGame. The
  /// default resolves the requested server-owned setup; tests fix its
  /// position. Call before serving: read without a lock thereafter.
  void SetChessOpener(ChessOpener opener);

  /// The wall clock every game's clocks read, absl::Now unless a test
  /// fixes it. Call before serving: read without a lock thereafter.
  void SetClock(std::function<absl::Time()> clock);

  /// Ends on time every clocked game (kClocked) this instance holds
  /// whose side to move has run out at the clock's now, through the same
  /// conditional commit a move takes: with several instances holding the
  /// room, one lands the ending and the rest rebase onto it. Returns how many this
  /// call ended.
  int SweepClocksOnce();
  /// Marks the pool's unmatched seeks past their deadline expired; how
  /// many. SweepClocksOnce runs it.
  int SweepSeeksOnce();
  /// Starts the pool's matched tables still waiting kQuickStartOverdueMs
  /// after this instance first saw them so; how many. SweepClocksOnce runs
  /// it.
  int StartOverdueMatchesOnce();

  /// Clocked games whose flag the store refused and that wait to be tried
  /// again; for tests.
  std::size_t FlagRetriesPending() {
    const std::lock_guard<std::mutex> lock(mu_);
    return flag_retry_at_.size();
  }

  /// Starts SweepClocksOnce on a thread every `interval` until the
  /// hub is destroyed. A second call changes nothing.
  void StartClocks(std::chrono::milliseconds interval = kClockTick);

  /// The engine chess bots ask; null, the default, seats no bot.
  /// Call before serving: read without a lock thereafter.
  void SetChessBotEngine(BotEngine<ChessBotAsk> engine);
  /// The engine go bots ask, as SetChessBotEngine's.
  void SetGoBotEngine(BotEngine<GoBotAsk> engine);

  /// Asked, for each human player, when this instance ends a chess game in
  /// a published room: 1d4 indexes them from the public feed. Called under
  /// the hub's lock, so it must not block (one_d4::IndexQueue::Submit). Null,
  /// the default, asks nothing.
  using ChessIndexer = std::function<void(const one_d4::IndexAsk&)>;
  void SetChessIndexer(ChessIndexer indexer);

  /// Plays the move of every bot this instance holds that has one to make
  /// (kEngineBots): the turn read under the lock, its game's engine asked
  /// without it, and the answer played through the same conditional
  /// commit as a player's move — only if the game is still where it was
  /// asked. A chess bot thinks for ChessBotMovetimeMs of its named
  /// strength, capped by its side's clock. An engine that fails, or
  /// answers what the game refuses, is asked again for that game after
  /// kEngineBotRetry, the bot's clock running meanwhile. Returns how many
  /// moves it played.
  int PlayEngineBotsOnce();

  /// The public chess feed past `after_archive_id` as one PGN archive, at
  /// most kChessHistoryLimit games. Reads the store only, so any
  /// instance answers.
  absl::StatusOr<std::string> ExportChessPgn(int64_t after_archive_id);

  /// One game of the public feed by its archive id, for its page; nullopt
  /// when the feed has none by that id. Reads the store only.
  absl::StatusOr<std::optional<moonbase::games::ChessReview>> PublishedChessReview(
      int64_t archive_id);

  /// Starts PlayEngineBotsOnce on a thread every `interval` until the hub
  /// is destroyed, if any game's engine is set. A second call changes
  /// nothing.
  void StartEngineBots(std::chrono::milliseconds interval = kEngineBotTick);

  /// One tick of every pong rally this instance runs: each paddle steps
  /// toward where its seat points (a bot's, where the bot does), the ball
  /// moves, and a miss is the table's point, committed as a move is. The
  /// seats and watchers get a frame every kPongFrameEvery ticks and on
  /// every point. A rally runs on the instance that last committed its
  /// table: a point another instance commits takes it away from this one,
  /// and a seat's paddle takes up a table in play that nothing here runs,
  /// from a serve. Returns how many rallies it ticked.
  int TickPongOnce();

  /// The pong rallies this instance runs; for tests.
  std::size_t PongRalliesHosted() {
    const std::lock_guard<std::mutex> lock(mu_);
    return pong_rallies_.size();
  }

  /// Forgets every rally, as a restart does; for tests.
  void DropPongRalliesForTest() {
    const std::lock_guard<std::mutex> lock(mu_);
    pong_rallies_.clear();
  }

  /// Starts TickPongOnce on a thread at pong's tick rate until the hub is
  /// destroyed. A second call changes nothing.
  void StartPongTicks();

  /// A frame every this many ticks: thirty a second.
  static constexpr int kPongFrameEvery = 2;

  /// How soon after its turn begins a bot starts to think.
  static constexpr std::chrono::milliseconds kEngineBotTick{100};
  /// How long a bot waits to ask again after its engine failed, or answered
  /// what the game refused: its clock running meanwhile.
  static constexpr std::chrono::milliseconds kEngineBotRetry{2000};

  /// How late a flag may land after the time ran out.
  static constexpr std::chrono::milliseconds kClockTick{250};
  /// How long a flag the store could not take waits before the sweep
  /// tries that game again.
  static constexpr std::chrono::milliseconds kFlagRetry{5000};
  /// A room's round robins live as long as it does; this many is
  /// an evening's worth, and a bound on what every wake reads.
  static constexpr std::size_t kMaxRoundRobinsPerRoom = 16;

  /// The tick between polls. deja scores roughly a request a second, so
  /// this is "about as often as there is something to show"; the jitter
  /// keeps a fleet of instances off a single second.
  static constexpr std::chrono::milliseconds kTapePollMin{1000};
  static constexpr std::chrono::milliseconds kTapePollMax{2000};

 private:
  void StartBot(std::shared_ptr<Responder> responder, BotLimits limits);

  struct Member {
    /// The member's chosen name (SetName); empty for none.
    std::string name;
    bool connected = true;
    int games_played = 0;
    int games_won = 0;
    int total_score = 0;
  };

  /// A game is a pre-start roster until startGame swaps in engine state.
  /// Once started, roster membership mirrors the engine's seats — every
  /// join/leave updates both, or a seat would stop receiving views.
  /// version is the entry's revision: every mutation bumps it through
  /// CommitEntryLocked (store or not), and with a store the commit only
  /// lands when the stored row holds the predecessor — that condition
  /// is what serializes instances. kind is fixed at creation and says
  /// which engine the state is; its adapter (adapters.h) reads it.
  struct GameEntry {
    GameKind kind = GameKind::kGolf;
    std::vector<std::string> roster;
    std::optional<HostedState> state;
    int64_t version = 0;
    /// A multi-game table's finished games this instance has sent
    /// gameEnded for: whichever path moved the table on, the views staged
    /// after it announce the rest. Held from a row, the games so far count
    /// as told.
    mutable std::size_t games_announced = 0;
    /// Members watching this kWatchable table from no seat: they hear
    /// its views and results. Presence, like the world: held here, never
    /// stored. A table that ends hands them its closed view; one erased
    /// without it hands them gameLeft (DropWatchersLocked).
    std::set<std::string> watchers;
    /// A waiting table's posted challenge, or its round robin's terms,
    /// stored with the row until the game starts on them.
    std::optional<HostedTerms> terms;
    /// The round robin pairing the table plays, fixed when it is
    /// opened.
    std::optional<EventTag> event;
    /// Not one way: a join returns a practising table to waiting.
    [[nodiscard]] bool started() const { return state.has_value(); }
  };

  struct Room {
    std::map<std::string, Member> members;
    std::map<std::string, GameEntry> games;
    /// Stamp of the last local change to what this instance holds for
    /// the room: a write to its rows (member upserts and drops, game
    /// commits and deletes) or a reconcile that adopted rows. Drawn from
    /// one hub-wide sequence, so a room dropped and held again never
    /// repeats a stamp. A catch-up that read the rows off mu_ compares
    /// it before and after: a change in between means the rows may
    /// predate local truth, and reconciling them would roll the room
    /// back to the moment of the read.
    uint64_t revision = 0;
    /// Whether the room publishes its chess games, as its row
    /// last said; a reconcile that finds it changed tells the members.
    bool chess_published = false;
    /// The room's round robins by id, as their rows last said; a
    /// reconcile that finds one changed tells the members.
    std::map<std::string, HubStore::ChessEventRow> round_robins;
  };
  /// Round robins whose games a commit just re-read, as (room, id): the
  /// next StageGameViewsLocked tells their rooms. Under mu_.
  mutable std::vector<std::pair<std::string, std::string>> round_robins_moved_;

  /// Events staged under the lock, delivered outside it. Delivery
  /// preserves staged order per recipient — callers stage in the order
  /// clients must observe (e.g. final views before gameEnded).
  struct Outbox {
    std::vector<std::pair<std::string, moonbase::games::GameEvents>> events;
    void To(const std::string& player_id, moonbase::games::GameEvents event) {
      events.emplace_back(player_id, std::move(event));
    }
  };

  /// Write-through ops staged under mu_ and — unlike the Outbox, whose
  /// delivery can block and so waits for unlock — handed to the store
  /// while still holding mu_ (Enqueue is a queue append, no I/O). That
  /// asymmetry is load-bearing: it is what makes queue order the truth's
  /// order when two mutations race.
  using Writes = std::vector<HubStore::Op>;

  /// A player's room, game, and game entry resolved together; fields are
  /// non-null/engaged only as far as the player is actually placed.
  struct GameRef {
    std::string room_id;
    Room* room = nullptr;
    std::string game_id;
    GameEntry* entry = nullptr;
  };

  void HandleCommand(const std::string& player_id, const moonbase::games::GameCommands& command);
  /// A move in `E`'s envelope: its adapter decodes it, and the hub runs
  /// what it decodes to.
  template <typename E>
  void HandleGameMove(const std::string& player_id, const typename Adapter<E>::Move& move);
  /// A bot to `player_id`'s table's next seat.
  void AddBotMove(const std::string& player_id, const AddBot& bot, GameKind kind);
  /// The table's one seat posts the terms it starts on.
  void PostTermsMove(const std::string& player_id, HostedTerms terms, GameKind kind);
  /// A quick race: into the pool room, then the second seat of the oldest
  /// seek that matches, or a seek of one's own; from one's own seek, a
  /// fresh deadline.
  void SeekMove(const std::string& player_id, WordchainTerms seek);
  /// Whether a pool table is a live seek `seek` may take: waiting for its
  /// second seat, before its deadline, on letters both accept.
  static bool SeekMatches(const GameEntry& entry, const WordchainTerms& seek, int64_t now_ms);
  /// Into the pool room from no room, opening it if nobody holds it; false
  /// when the store could not say. Callers hold mu_.
  bool EnterPoolLocked(const std::string& player_id, Outbox& outbox, Writes& writes);
  /// `player_id` takes a seek's second seat, on its letters or theirs.
  /// Callers hold mu_.
  std::optional<games_hub::Refusal> TakeSeekLocked(const std::string& player_id,
                                                   const std::string& game_id,
                                                   const WordchainTerms& seek, Outbox& outbox,
                                                   std::function<void()>& filled);
  /// A seek's terms, as `next` makes them of its waiting entry; nothing
  /// from `next` refuses. Callers hold mu_.
  std::optional<games_hub::Refusal> RepostSeekLocked(
      const GameRef& ref,
      const std::function<std::optional<WordchainTerms>(const GameEntry&)>& next,
      Outbox& outbox);
  /// The table `player_id` opens in their room, on `terms` when given.
  /// Callers hold mu_.
  std::optional<games_hub::Refusal> CreateGameLocked(const std::string& player_id, GameKind kind,
                                                     const std::optional<HostedTerms>& terms,
                                                     Outbox& outbox);
  /// The start a table makes once its last seat fills (Adapter::
  /// FilledStart), to run once the lock that seated it is released; null
  /// when it makes none. Callers hold mu_.
  std::function<void()> FilledStartLocked(const std::string& player_id, const GameEntry& entry);
  /// `player_id` watches a kWatchable table in its room from no seat;
  /// `kind` is the game whose envelope asked.
  void WatchMove(const std::string& player_id, const std::string& game_id, GameKind kind);
  /// Where a pong seat's paddle points.
  void PaddleMove(const std::string& player_id, const moonbase::games::PongPaddle& paddle);
  /// Runs a pong table's rally here from a serve, if the table is in play
  /// and nothing here runs it yet. Callers hold mu_.
  void HostPongLocked(const std::string& room_id, const std::string& game_id,
                      const GameEntry& entry);
  /// The room's finished chess games, its review of one, and publishing
  /// them. The archive is read off the hub's lock.
  void ChessHistoryMove(const std::string& player_id);
  /// The room's finished go games, each with its SGF record.
  void GoHistoryMove(const std::string& player_id);
  void ChessReviewMove(const std::string& player_id,
                       const moonbase::games::ChessReviewRequest& review);
  void PublishChessMove(const std::string& player_id, bool published);
  /// Round robins: any member creates one, its creator withdraws
  /// entrants and records forfeits, and any member asks for the room's.
  /// A new one's terms name its game; the rest take the game whose
  /// envelope asked, each game's moves serving its own round robins.
  void CreateRoundRobinMove(const std::string& player_id, const std::vector<std::string>& entrants,
                            const HostedTerms& terms);
  void WithdrawMove(const std::string& player_id, const moonbase::games::ChessWithdraw& withdraw,
                    GameKind kind);
  void ForfeitMove(const std::string& player_id, const moonbase::games::ChessForfeit& forfeit,
                   GameKind kind);
  void RoundRobinsMove(const std::string& player_id, GameKind kind);
  /// Opens a table for the player's pairing with `opponent`.
  void PlayRoundRobinMove(const std::string& player_id,
                          const moonbase::games::ChessPlayRoundRobin& play, GameKind kind);
  /// The tables playing a round robin's pairings now, by pairing index.
  std::map<int, std::string> LiveTablesLocked(const Room& room,
                                              const std::string& round_robin_id) const;
  /// Whether a round robin game's table has ended the game it last
  /// started: a pairing's result if the table plays one.
  static bool TableGameOver(const GameEntry& entry);
  /// The pairing a tagged table plays, if its round robin is held.
  const Pairing* PairingOfLocked(const Room& room, const GameEntry& entry) const;
  /// After a commit ends a tagged table's game: the round robins' games
  /// re-read from the archive, their views staged with the next game
  /// views. Callers hold mu_.
  void RefreshRoundRobinGamesLocked(const std::string& room_id);
  /// The creator's `change` to one of the player's room's round robins,
  /// committed on its version and retried over a sibling's; every member
  /// held here hears the result. While the creator is away an entrant
  /// moderates, unless among the change's `parties`. Callers hold mu_.
  std::optional<games_hub::Refusal> ModerateRoundRobinLocked(
      const std::string& player_id, const std::string& round_robin_id, GameKind kind,
      const std::vector<std::string>& parties,
      const std::function<std::optional<games_hub::Refusal>(HubStore::ChessEventRow&)>& change,
      Outbox& outbox);
  /// Tells every member of `room` held here how a round robin stands.
  void StageRoundRobinLocked(const Room& room, const HubStore::ChessEventRow& row,
                             Outbox& outbox) const;
  /// Tells every member of `room` held here that its games are published
  /// or withdrawn, by `by` when this instance knows who.
  void StagePublishedLocked(const Room& room, bool published, const std::optional<std::string>& by,
                            Outbox& outbox) const;
  /// Out of whatever table the player watches, in its room; callers hold
  /// mu_. The table watched, if any. Every way of sitting down or leaving
  /// the room comes through here first.
  std::optional<std::string> StopWatchingLocked(const std::string& player_id);
  /// The lobby member: the session's world is its room's, or the plaza's.
  void HandleLobby(const std::string& player_id, const moonbase::games::LobbyAction& action);
  /// The world key a session stands in, or would: its room, else the plaza.
  std::string WorldOfLocked(const std::string& player_id) const;
  /// Stages the world's deliveries as lobby events; callers hold mu_.
  void SendWorldLocked(World::Deliveries& deliveries);
  /// Out of whatever world the session stood in, the rest of it told;
  /// callers hold mu_. Shared by every way of leaving: the close path,
  /// LeaveEverywhere, and a room change.
  void LeaveWorldLocked(const std::string& player_id);
  /// The voice member: voice is the session's room's.
  void HandleVoice(const std::string& player_id, const moonbase::games::VoiceAction& action);
  /// Stages voice's deliveries as voice events; callers hold mu_.
  void SendVoiceLocked(Voice::Deliveries& deliveries);
  /// Out of the room's voice, the rest of it told; callers hold mu_.
  /// Wherever a session leaves its world, it leaves voice too.
  void LeaveVoiceLocked(const std::string& player_id);
  /// The lifecycle moves both games share. Create and join are told
  /// which game's envelope asked — a golf join of a castle table is
  /// refused, so nobody is seated at a table whose vocabulary they do not
  /// speak; start and leave read the table's kind. The room-wide
  /// gameCreated is the one event that crosses: a room hears every table
  /// in that table's own envelope.
  void CreateGameMove(const std::string& player_id, GameKind kind,
                      const std::optional<HostedTerms>& terms);
  void JoinGameMove(const std::string& player_id, const std::string& game_id, GameKind kind);
  /// Out of the player's table, or out of watching one at a kWatchable
  /// game's.
  void LeaveTableMove(const std::string& player_id, GameKind kind);
  /// A startGame in `E`'s envelope: on a seated table with next_game, its
  /// next game; otherwise StartGameMove.
  template <typename E>
  /// `matched`: the hub's own start of a table that filled (FilledStart),
  /// the one way a pool table starts.
  void StartMove(const std::string& player_id, StartGame<typename Adapter<E>::Start> request,
                 bool matched = false);
  /// The player's table opens on its own game, on `start` if that game is
  /// `E` and on its defaults otherwise.
  template <typename E>
  void StartGameMove(const std::string& player_id, typename Adapter<E>::Start start,
                     bool matched = false);
  /// Every in-game engine move: the transition, then the fan-out (views,
  /// turn change, game end) the result implies. A move on another game's
  /// table is refused.
  template <typename E>
  void TableEngineMove(const std::string& player_id, const Transition<E>& move);
  /// One game's PlayEngineBotsOnce.
  template <typename A>
  int PlayBotsOnce();
  /// Whether a `kind` table's bots have an engine to ask.
  bool HasBotEngine(GameKind kind) const;

  /// TableEngineMove's commit loop on a resolved game, as `player_id`'s
  /// seat: the refusal if there is one, and otherwise the fan-out staged.
  /// The clock sweep calls it for the seat on turn, which sent
  /// nothing and so is told nothing of a refusal.
  template <typename E>
  std::optional<games_hub::Refusal> ApplyTableEngineMoveLocked(GameRef ref,
                                                               const std::string& player_id,
                                                               const Transition<E>& move,
                                                               Outbox& outbox);
  /// The sweep's flag on a clocked table whose side to move ran out at
  /// `now_ms`, as that seat's move; the refusal if the commit found the
  /// game moved on.
  std::optional<games_hub::Refusal> FlagLocked(GameRef ref, int64_t now_ms, Outbox& outbox);
  template <typename E>
  std::optional<games_hub::Refusal> FlagEngineLocked(GameRef ref, int64_t now_ms, Outbox& outbox);
  /// Epoch milliseconds on the hub's clock.
  int64_t NowMs() const;

  /// Stream-side observability: the aura chain instruments
  /// only unary requests, so admissions, live-session count, disconnects,
  /// and the command/event flow are counted here. All no-ops when no
  /// recorder is injected.
  void Count(const char* name, const std::map<std::string, std::string>& attributes = {});
  /// How `seeks` quick-race seeks ended: matched, expired or withdrawn
  /// (quick_seeks), and the milliseconds they waited (quick_seek_wait_ms),
  /// declared for matched and withdrawn only: an expiry always waits
  /// kQuickSeekMs.
  void CountSeeksEnded(const char* outcome, int seeks, int64_t waited_ms);

  /// Declares every series in DeclaredCounterSeries() at construction so
  /// each exports a zero baseline before it counts anything.
  void DeclareMetrics();
  void TrackActive(int delta);
  void CountCommand(const moonbase::games::GameCommands& command);
  /// games_started / games_finished, beside the game_* event lines and in
  /// their vocabulary, whether or not this deployment records those.
  void CountGameStarted(std::string_view game);
  void CountGameFinished(const GameFinished& finished);
  /// Every event leaves through here so its series sees each send.
  void Send(const std::string& player_id, moonbase::games::GameEvents event,
            opal::server::DeliveryClass delivery = {});

  /// Loads the room's retained history and sends one roomChatHistory to
  /// the just-admitted player — nobody else; the room already has it.
  /// Call outside mu_ (the load may reach a database) and after the
  /// stream's roomState, the order the model documents. A failed load is
  /// counted and skipped rather than failing the join: live delivery
  /// catches the client up from here, and overlap is legal anyway.
  void SendChatHistory(const std::string& room_id, const std::string& player_id);

  /// Births the room's chat cursor at the newest retained message id,
  /// inside the same mu_ hold that makes the room held — the reason no
  /// message can ever be skipped: an append cannot commit "behind" a
  /// cursor whose seed read shares the critical section that made its
  /// sender's membership visible, and everything at or below the seed
  /// predates every local member's history replay. A failed seed read
  /// leaves the cursor at 0, which fails toward re-delivering retained
  /// rows (clients dedupe by id) — never toward losing one. createRoom
  /// births its cursor directly at 0 instead: the room provably has no
  /// rows, and its creator's first append must not be read as the past.
  void SeedChatCursorLocked(const std::string& room_id);

  /// The one path every live chat row takes to local members: load pages
  /// above the room's cursor, stage rows to current members, advance,
  /// repeat while pages come back full. Local appends call this after
  /// their commit instead of staging directly, which is what makes a
  /// remote commit our append raced past (a lower id committed just
  /// before ours) reach locals in id order — a blind "deliver mine,
  /// advance cursor" would step over it. Remote wakes, our own wakes,
  /// duplicate wakes, and channel-active signals all funnel here too;
  /// the cursor makes every redundant call a cheap no-op, and a per-room
  /// in-flight flag collapses concurrent pumps into one. Cursors are
  /// only ever read here, never created: SeedChatCursorLocked births
  /// them with the room, so a missing cursor means a stale wake.
  ///
  /// Call outside mu_ (it takes mu_ itself, and reads may reach a
  /// database). A pump for a room this instance no longer holds delivers
  /// nothing and resurrects nothing.
  void PumpChat(const std::string& room_id);

  void SetConnected(const std::string& player_id, bool connected);
  std::optional<std::string> CurrentRoom(const std::string& player_id);
  Room* FindRoomLocked(const std::string& player_id);
  std::optional<GameRef> FindGameLocked(const std::string& player_id);
  /// Removes the player from their game and room (deliberate leave or
  /// grace expiry — never a mere close, which only parks the seat) and
  /// stages every notification that implies.
  void LeaveEverywhere(const std::string& player_id, Outbox& outbox, Writes& writes);
  /// `looking_again`: the leave is a seek giving way to one already open,
  /// which ends in a match, not a withdrawal.
  void LeaveGameLocked(const std::string& player_id, Outbox& outbox, Writes& writes,
                       bool looking_again = false);
  void BroadcastRoom(const std::string& room_id);

  /// The bounded label on hub_rejections{kind} (hub_metrics.h).
  using RejectKind = games_hub::RejectKind;

  /// The flows that work under mu_ and Reject after releasing it stage
  /// one of these (hub_metrics.h).
  using Refusal = games_hub::Refusal;
  void Reject(const std::string& player_id, RejectKind kind, std::string reason);
  void Reject(const std::string& player_id, Refusal refusal);
  void OnExpired(const std::string& player_id);
  /// The reap decision both expiry paths share: one fresh read of the
  /// member's room, then LeaveEverywhere unless the row says connected —
  /// a row back at connected belongs to a live session somewhere (their
  /// new instance, or a sibling that held them all along) and must not
  /// be reaped from here. Returns whether the member was reaped.
  bool ReapUnlessResumedElsewhere(const std::string& player_id);
  /// Waits out one grace period from boot, then reaps every restored
  /// member no session reclaimed (#1295): the registry can only arm
  /// grace for seats it admitted, so without this a restart converts a
  /// parked member's five-minute grace into forever-membership — and a
  /// stale membership is what turns a share-link join into "room
  /// unavailable or already in a room" (muchq.github.io#260).
  void BootReaperMain();
  /// The poll thread's body: PollTapeOnce on the jittered tick above.
  void TapePollerMain();
  void Deliver(Outbox& outbox);
  /// Hands staged ops to the store's writer queue. Callers hold mu_ (see
  /// Writes above). Asynchronous — clients may be told before the row
  /// lands. Always leaves writes empty.
  void EnqueueWritesLocked(Writes& writes);
  /// Stamps the room with the next revision (see Room::revision). A
  /// room this instance no longer holds is skipped.
  void TouchRoomLocked(const std::string& room_id);

  /// Write-through staging; callers hold mu_.
  void StageLocked(Writes& writes, HubStore::Op op) const;
  void StageMemberLocked(const std::string& room_id, const std::string& player_id,
                         const Member& member, Writes& writes) const;
  /// The async batch's wake-up rider: remote instances holding the room
  /// refresh once the writes staged before it have landed.
  void StageWakeLocked(const std::string& room_id, Writes& writes) const;

  /// One synchronous conditional commit of the entry's next revision.
  /// kCommitted adopts the candidate roster/state at version+1
  /// (a MemoryHubStore only this hub writes cannot lose the race; tests
  /// share one across hubs to drive kRebased). kRebased means
  /// another instance committed first: the entry now holds the stored
  /// truth — revalidate and retry. kGone: the game vanished remotely
  /// (the entry is untouched; the caller drops it). kUnavailable: the
  /// commit's fate is unknown; nothing was adopted.
  enum class Commit { kCommitted, kRebased, kGone, kUnavailable };
  /// `terms` is a waiting table's terms to commit; null keeps the
  /// entry's. A started row carries none.
  Commit CommitEntryLocked(const std::string& room_id, const std::string& game_id, GameEntry& entry,
                           const std::vector<std::string>& roster,
                           const std::optional<HostedState>& state,
                           const std::vector<HubStore::StatsDelta>* finish,
                           const std::optional<HostedTerms>* terms = nullptr);

  /// Shared chat/room dispatch for OnNotify and OnChannelActive.
  /// `from_active` skips the own-instance filter (active has no payload)
  /// and uses change-gated projection for rooms so reconnect catch-up
  /// does not re-fan identical state.
  void WakeChannel(const std::string& channel, const std::string& payload, bool from_active);

  /// Notify/active catch-up for a held room: Flush+LoadRoom off mu_
  /// (PumpChat's pattern), then reconcile under the lock. Keeps the
  /// listener poll thread from holding mu_ across DB round trips on a
  /// reconnect storm. Rows read while the room changed locally are not
  /// trusted: the read is retried, and a room that keeps moving is
  /// re-read under the lock.
  void CatchUpRoom(const std::string& room_id, bool project_always);

  /// The under-lock read: flush our own queue (so the read is never
  /// older than local truth), re-read the room's rows, reconcile, and
  /// re-project views to local members. Join, joinGame and the reap path
  /// call it directly, and CatchUpRoom falls back to it when a room keeps
  /// moving; it materializes a room another instance created. Callers
  /// hold mu_.
  ///
  /// Returns whether the store answered the read — false is an outage, not
  /// an absent room, and the join paths label their refusal kUnavailable on
  /// it rather than blaming the client's state.
  bool RefreshRoomLocked(const std::string& room_id, Outbox& outbox, bool project_always);
  /// Returns whether local membership/games changed. When
  /// `project_always` is false, skips re-project on a no-op catch-up.
  bool ReconcileRoomLocked(const std::string& room_id, const HubStore::RoomRows& rows,
                           Outbox& outbox, bool project_always = true);
  /// Erases the game and its player mappings — for games the database
  /// says no longer exist. Only its watchers are told.
  void DropGameLocked(const GameRef& ref, Outbox& outbox);
  /// A table going without a final view: each watcher hears gameLeft and
  /// watches nothing. Callers hold mu_.
  void DropWatchersLocked(const std::string& game_id, GameEntry& entry, Outbox& outbox);
  void ListenRoomLocked(const std::string& room_id);
  void UnlistenRoomLocked(const std::string& room_id);

  /// Builders; callers hold mu_.
  moonbase::games::RoomState RoomStateLocked(const std::string& room_id, const Room& room) const;
  void StageRoomStateLocked(const std::string& room_id, Outbox& outbox) const;
  /// What the table's views read besides its engine (adapter.h), as of
  /// now.
  TableContext ContextLocked(const std::string& game_id, const GameEntry& entry) const;
  /// One viewer's gameJoined in the table's own vocabulary.
  moonbase::games::GameEvents JoinedEventLocked(const std::string& game_id, const GameEntry& entry,
                                                const std::string& viewer_id) const;
  void StageGameViewsLocked(const std::string& game_id, const GameEntry& entry,
                            Outbox& outbox) const;
  /// The game-over ceremony: final face-up views, then gameEnded, then
  /// the game is erased locally. Shared by the local finisher and the
  /// refresh path (a game another instance finished).
  void StageGameOverLocked(Room& room, const std::string& game_id, Outbox& outbox);
  /// Writes one domain event (game_events.h), if this deployment records
  /// them. `build` renders the line under the same instant the log files
  /// it by, so an event's timestamp and the hour it rolls into cannot
  /// disagree. Called under mu_, where every emit site already is.
  template <typename Build>
  void RecordLocked(Build&& build) {
    if (!event_writer_) return;
    const absl::Time now = absl::Now();
    event_writer_(now, build(now));
  }
  /// Adds a finish's stat deltas to the room's members; the same numbers
  /// rode the finish commit.
  void MirrorStatsLocked(Room& room, const std::vector<HubStore::StatsDelta>& deltas);
  /// The local finisher: mirrors the finish commit's stat deltas into the
  /// local member rows (after a kUnavailable leave, with no known commit)
  /// and runs the ceremony.
  void FinalizeGameLocked(const std::string& room_id, Room& room, const std::string& game_id,
                          Outbox& outbox);

  const std::shared_ptr<TicketVault> vault_;
  const std::shared_ptr<cards::Dealer> dealer_;
  const std::shared_ptr<IdGenerator> ids_;
  const std::shared_ptr<futility::otel::MetricsRecorder> metrics_;
  const std::shared_ptr<HubStore> store_;
  const std::shared_ptr<ChatStore> chat_store_;
  const RateLimits limits_;
  const HubTestHooks hooks_;
  /// ADR-0020 reconnect grace, shared by the registry's per-seat timers
  /// and the boot reaper's one cohort deadline. Zero disables both.
  const std::chrono::seconds grace_period_;
  /// Rides every commit and rider as the notify payload, so an instance
  /// can tell its own wake-ups from the ones that carry news.
  const std::string instance_id_;
  std::mutex mu_;
  pg::Listener* listener_ = nullptr;  // owned by the caller; guarded by mu_
  EventWriter event_writer_;          // guarded by mu_; unset writes nothing
  std::unordered_map<std::string, Room> rooms_;
  /// Source of Room::revision stamps.
  uint64_t room_revisions_ = 0;
  /// The lobby's worlds, one per room and the plaza; guarded by mu_.
  World world_;
  /// The delivery class of each world update (opal #227). Under mu_.
  MoveCoalescing move_coalescing_;
  /// Each room's voice; guarded by mu_.
  Voice voice_;

  /// Where live chat delivery stands for one held room. `delivered` is
  /// the highest message id every current local member has been staged.
  /// A cursor is born in the same mu_ critical section that makes its
  /// room held — SeedChatCursorLocked — and dies with the room, so every
  /// held room has one and PumpChat never creates them. `pumping`/`again`
  /// collapse concurrent PumpChat calls into one drain.
  struct ChatCursor {
    int64_t delivered = 0;
    bool pumping = false;
    bool again = false;
  };
  std::unordered_map<std::string, ChatCursor> chat_cursors_;

  std::unordered_map<std::string, std::string> player_room_;
  /// Each session's chosen name, carried into every room it joins;
  /// absent for none. Dropped with the seat when its grace runs out.
  std::unordered_map<std::string, std::string> player_names_;
  std::unordered_map<std::string, std::string> player_game_;

  /// The boot cohort (#1295): members RestoreFromStore rebuilt, minus
  /// everyone a session reclaimed since. Guarded by mu_; drained once by
  /// the boot reaper at boot + grace_period_. The stop flag has its own
  /// mutex so the destructor never contends with a reap in progress.
  std::unordered_set<std::string> restored_pending_;
  /// RestoreFromStore ran to completion — the real once-guard, since a
  /// restore that found nothing (or zero grace) arms no thread and a
  /// joinable() check would wave the second call through.
  bool restored_ = false;
  std::mutex reaper_mu_;
  std::condition_variable reaper_cv_;
  bool reaper_stop_ = false;
  std::thread boot_reaper_;

  /// deja's tape. The client is set once before serving and read
  /// without a lock thereafter. tape_seq_ (the newest seq fanned out) and
  /// tape_priming_ (whether the next poll's events are dropped rather than
  /// shown) belong to whoever calls PollTapeOnce and to nobody else;
  /// tape_polling_ mirrors the gauge's level and moves under mu_, with the
  /// occupancy it answers.
  std::shared_ptr<deja::Client> tape_;
  std::int64_t tape_seq_ = 0;
  bool tape_priming_ = true;
  bool tape_polling_ = false;
  std::mutex tape_mu_;
  std::condition_variable tape_cv_;
  bool tape_stop_ = false;
  std::thread tape_poller_;

  /// The room heartbeat's stop flag and thread, apart from mu_ like the
  /// other background threads.
  std::mutex heartbeat_mu_;
  std::condition_variable heartbeat_cv_;
  bool heartbeat_stop_ = false;
  std::thread heartbeat_;

  /// Chess's opening and every game's clock, set before serving.
  ChessOpener chess_opener_;
  /// Per (room, game): the epoch ms before which the sweep does not retry
  /// a flag the store refused as unavailable. Guarded by mu_.
  std::map<std::pair<std::string, std::string>, int64_t> flag_retry_at_;
  /// Per (room, game): when the sweep first saw it matched and still
  /// waiting to start. Guarded by mu_.
  std::map<std::pair<std::string, std::string>, int64_t> match_seen_at_;
  std::function<absl::Time()> clock_;
  std::mutex clock_mu_;
  std::condition_variable clock_cv_;
  bool clock_stop_ = false;
  std::thread clocks_;

  /// Engine bots: each game's engine, set before serving; per (room,
  /// table) the game, counted by the table's finished games, whose engine
  /// failed and the epoch ms before which it is not asked again (guarded
  /// by mu_); and the bot thread.
  struct BotRetry {
    std::size_t game;
    int64_t until;
  };
  std::tuple<BotEngine<ChessBotAsk>, BotEngine<GoBotAsk>> bot_engines_;
  ChessIndexer chess_indexer_;
  std::map<std::pair<std::string, std::string>, BotRetry> bot_retry_at_;
  std::mutex engine_bot_mu_;
  std::condition_variable engine_bot_cv_;
  bool engine_bot_stop_ = false;
  std::thread engine_bots_;

  /// Pong's rallies by (room, table): the motion between points, which no
  /// store holds. A rally is this instance's to run while it is here; the
  /// targets are where each seat last pointed. Guarded by mu_.
  struct PongRally {
    pong::Rally rally;
    std::array<pong::Vec2, pong::kSeats> targets;
    /// Ticks run here, and the frame tick they count on from: the clock's
    /// when the rally was taken up, so frames never run backwards across
    /// instances.
    int64_t ticks = 0;
    int64_t first_tick = 0;
  };
  std::map<std::pair<std::string, std::string>, PongRally> pong_rallies_;
  /// Pong tables another instance has committed since this one loaded
  /// them: a seat's paddle takes up none of these, which would run a
  /// second rally beside that instance's. One this instance commits
  /// leaves the set. Guarded by mu_.
  std::set<std::pair<std::string, std::string>> pong_elsewhere_;
  std::mutex pong_tick_mu_;
  std::condition_variable pong_tick_cv_;
  bool pong_tick_stop_ = false;
  std::thread pong_ticks_;

  /// Set before serving and read without a lock thereafter, like the
  /// tape's client; one per responder. Cleared first in ~GamesHub: their
  /// workers deliver through PumpChat, so they must be gone before
  /// anything that reaches.
  std::vector<std::unique_ptr<RoomBot>> bots_;

  // Declared last: destroyed first, joining registry threads before the
  // maps its on_expired callback touches go away. (The boot reaper is
  // joined earlier still, explicitly, in ~GamesHub.)
  Registry registry_;
};

}  // namespace games_hub

#endif
