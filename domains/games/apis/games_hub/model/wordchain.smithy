$version: "2.0"

namespace moonbase.wordchain

use moonbase.games#CreateGame
use moonbase.games#GameCreated
use moonbase.games#GameLeft
use moonbase.games#GameStarted
use moonbase.games#JoinGame
use moonbase.games#LeaveGame
use moonbase.games#PlayerIds

// Wordchain's vocabulary: a word ladder race. Two to four seats climb the
// same puzzle, each on their own ladder, against one clock: from the start
// word to the target, one letter at a time, every rung a word. The first
// runner to reach the target wins a heads-up race. In a regular room, the
// fewest steps wins and an earlier finish breaks a tie. A table stays open until
// fewer than two seats remain; a lone seat races alone, for practice. It rides the room's Play stream as one
// `wordchain` member per direction and reuses the shared lifecycle shapes
// but startGame, which names the race. Shapes are prefixed `Wordchain`:
// codegen flattens every namespace into one.

/// The wordchain envelope on the command stream.
structure WordchainCommand {
    @required
    move: WordchainMove
}

/// startGame opens the first race. Once a race is over it asks for the
/// next, or agrees to the one asked (WordchainNextRace). A lone seat's races
/// are practice, and start at once.
union WordchainMove {
    createGame: CreateGame
    createInviteRace: WordchainInviteRace
    joinGame: JoinGame
    startGame: WordchainStartGame
    declineRace: WordchainDeclineRace
    leaveGame: LeaveGame
    play: WordchainPlay
    retract: WordchainRetract
    seek: WordchainSeek
}

/// Open a two-player race in the caller's room. It starts when the second
/// player joins.
structure WordchainInviteRace {
    @range(min: 3, max: 5)
    letters: Integer
}

/// Not now, to the next race asked. From its asker, it is withdrawn.
structure WordchainDeclineRace {}

/// The race to run; absent fields take 4 letters and 180 seconds. Ignored
/// when agreeing to a race already asked.
structure WordchainStartGame {
    @range(min: 3, max: 5)
    letters: Integer

    @range(min: 60, max: 600)
    seconds: Integer
}

/// The next rung on the sender's ladder: a word one letter from their
/// last, in any case.
structure WordchainPlay {
    @required
    @length(min: 3, max: 5)
    word: String
}

/// Takes back the sender's last rung, until they finish.
structure WordchainRetract {}

/// A quick race: one opponent, found in the hub's public pool. The sender
/// takes the second seat of the oldest seek that matches, or opens one of
/// their own; the race starts by itself 3 s after the second seat fills.
/// Sent from a seek of their own that expired, it looks again. Leaving the
/// room cancels it.
structure WordchainSeek {
    /// Absent is any; two seeks match when either is any or both agree.
    @range(min: 3, max: 5)
    letters: Integer
}

/// The wordchain envelope on the event stream.
structure WordchainEvent {
    @required
    update: WordchainUpdate
}

union WordchainUpdate {
    gameJoined: WordchainGameJoined
    gameState: WordchainGameState
    gameCreated: GameCreated
    gameStarted: GameStarted
    gameEnded: WordchainGameEnded
    gameLeft: GameLeft
}

structure WordchainGameJoined {
    @required
    view: WordchainView
}

structure WordchainGameState {
    @required
    view: WordchainView
}

/// A race is over; the view after it carries the same result.
structure WordchainGameEnded {
    @required
    result: WordchainResult
}

/// A race's end.
structure WordchainResult {
    /// finished | timeout | leave: a runner reached the target, the clock
    /// ran out, or too few seats stayed.
    @required
    ending: String

    /// The first finisher in a heads-up race. Regular room races may have
    /// multiple winners. Empty if nobody finished.
    @required
    winners: PlayerIds

    /// Finishers best first, then everyone else in the order they joined.
    @required
    standings: PlayerIds
}

/// One seat's view of the table. While a race runs it sees its own ladder
/// and only how far everyone else has climbed; once it is over, every
/// ladder.
structure WordchainView {
    @required
    gameId: String

    /// waiting | racing | over | closed: over between races, closed once
    /// too few seats remain.
    @required
    phase: String

    /// The race's puzzle, its clock in epoch milliseconds, and how many
    /// words a shortest ladder holds, both ends included; absent while
    /// waiting.
    start: String
    target: String
    par: Integer
    startedAtMs: Long
    deadlineMs: Long

    /// The word list the race is played against: enable.
    lexicon: String

    /// A shortest ladder, start and target included, once the race is
    /// over; absent before, and for races stored before puzzles kept one.
    solution: WordchainWords

    /// Every runner of the race (or every seat, while waiting), in the
    /// order they joined.
    @required
    runners: WordchainRunners

    /// The race's end, once it is over.
    result: WordchainResult

    /// The next race, asked and not yet settled; only between races.
    nextRace: WordchainNextRace

    /// The race's rule: the first to finish wins at once, or the fewest
    /// steps does. Absent while waiting.
    firstFinishWins: Boolean

    /// Races this table has ended.
    @required
    racesPlayed: Integer

    /// A lone seat racing for practice: nobody wins and nothing is
    /// recorded. A join ends it, and the table waits to start a real race.
    @required
    practice: Boolean

    /// A quick race's table looking for its second seat; absent elsewhere.
    seek: WordchainSeekState

    /// A race waiting for a friend to join using the room code.
    invite: WordchainInviteRace
}

/// An invitation to the next race. It settles once every seat has answered
/// or at its deadline, silence declining: with two or more in, the race
/// starts on a 3 s countdown and the rest sit it out; otherwise the
/// invitation goes. Its asker declining or anyone leaving also ends it.
structure WordchainNextRace {
    @required
    askedBy: String

    @required
    letters: Integer

    @required
    seconds: Integer

    @required
    expiresAtMs: Long

    /// In the order they agreed, the asker first.
    @required
    accepted: PlayerIds

    @required
    declined: PlayerIds
}

/// A seek as its table shows it.
structure WordchainSeekState {
    /// Absent is any.
    letters: Integer

    /// When the pool stops offering it, in epoch milliseconds; the hub's.
    @required
    deadlineMs: Long

    /// Past its deadline unmatched: out of the pool, the seat kept. A seek
    /// sent from the table looks again.
    @required
    expired: Boolean
}

list WordchainRunners {
    member: WordchainRunner
}

structure WordchainRunner {
    @required
    playerId: String

    /// Rungs climbed so far, the target among them once finished.
    @required
    words: Integer

    /// When the ladder reached the target.
    finishedAtMs: Long

    /// Left the table; their ladder and any finish still count.
    @required
    left: Boolean

    /// True for a seat not in this race; absent otherwise.
    sittingOut: Boolean

    /// The rungs after the start: the viewer's own always, everyone's once
    /// the race is over.
    ladder: WordchainWords

    /// Races this runner has won at the table.
    @required
    wins: Integer
}

list WordchainWords {
    member: String
}
