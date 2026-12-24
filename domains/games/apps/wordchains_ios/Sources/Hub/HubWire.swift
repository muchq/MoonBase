import Foundation

// The games hub's one stream (domains/games/apis/games_hub), the part a
// word ladder race needs. JSON-text frames both ways (smithy-cpp
// ADR-0018): {"event": "<member>", "payload": {...}} up and down, and
// {"exception": "<shape>", "payload": {"message": ...}} for a refusal
// that ends the stream. Shapes follow model/games.smithy and
// model/wordchain.smithy; chat, the world, voice and the other games ride
// the same stream and are read past.

/// What `POST /games/v2/session` mints: a single-use ticket for the
/// socket, and a resume token that is the player.
struct HubSession: Decodable, Equatable {
    let playerId: String
    let ticket: String
    let resumeToken: String
    /// The oldest app version the hub races with; absent when any will do.
    var minIosVersion: String?
}

enum HubEndpoints {
    /// The socket subprotocol that selects JSON-text frames.
    static let subprotocol = "smithy.eventstream.v1+json"
    static let production = URL(string: "wss://api.muchq.com/games/v2/play")!
    /// The public room a quick race's seek waits in (games_hub kQuickRoomId).
    static let quickRoomId = "quick-wordchain"

    /// Who the mint says is asking, for the hub's metrics (games_hub
    /// client_tag.h): the app and its version, or the app alone.
    static func client(info: [String: Any]?) -> String {
        guard let version = info?["CFBundleShortVersionString"] as? String, !version.isEmpty else { return "ios" }
        return "ios/\(version)"
    }

    /// This build's.
    static let appClient = client(info: Bundle.main.infoDictionary)

    /// The mint lives beside the play socket: same host, http(s) for ws(s);
    /// `client` names who asks.
    static func sessionURL(play: URL, client: String?) -> URL {
        var parts = URLComponents(url: play, resolvingAgainstBaseURL: false)!
        parts.scheme = play.scheme == "wss" ? "https" : "http"
        parts.path = "/games/v2/session"
        parts.queryItems = client.map { [URLQueryItem(name: "client", value: $0)] }
        return parts.url!
    }

    /// The mint's body: the resume token, to come back as the same player,
    /// or nothing, to be a new one.
    static func mintBody(resumeToken: String?) -> Data {
        try! JSONSerialization.data(withJSONObject: resumeToken.map { ["resumeToken": $0] } ?? [String: String]())
    }

    /// A Retry-After in seconds, the form the hub sends; an HTTP-date or
    /// anything else is no answer, and the backoff stands.
    static func retryAfter(_ value: String?) -> TimeInterval? {
        guard let value, let seconds = Int(value.trimmingCharacters(in: .whitespaces)), seconds >= 0 else { return nil }
        return TimeInterval(seconds)
    }

    static func socketURL(play: URL, ticket: String) -> URL {
        var parts = URLComponents(url: play, resolvingAgainstBaseURL: false)!
        // Percent-encode as encodeURIComponent does, '+' included.
        var allowed = CharacterSet.urlQueryAllowed
        allowed.remove(charactersIn: "+&=")
        parts.percentEncodedQuery = "ticket=" + (ticket.addingPercentEncoding(withAllowedCharacters: allowed) ?? ticket)
        return parts.url!
    }
}

// MARK: - Commands

enum WordchainMove: Equatable {
    case createInviteRace(letters: Int?)
    case joinGame(String)
    /// The first race. Once one is over, asks for the next or agrees to the
    /// one asked, whose letters stand. The hub's default clock (180 s).
    case startGame(letters: Int)
    /// Not now, to the next race asked; from its asker, never mind.
    case declineRace
    case leaveGame
    case play(String)
    case retract
    /// A quick race: one opponent from the hub's pool, on these letters or
    /// any. Sent from one's own seek, it looks again.
    case seek(letters: Int?)
}

enum HubCommand: Equatable {
    case createRoom
    case joinRoom(String)
    case leaveRoom
    case wordchain(WordchainMove)

    /// One frame, keys sorted so the same command is always the same bytes.
    func encoded() -> Data {
        let (event, payload) = parts
        let frame: [String: Any] = ["event": event, "payload": payload]
        return try! JSONSerialization.data(withJSONObject: frame, options: [.sortedKeys])
    }

    private var parts: (String, [String: Any]) {
        switch self {
        case .createRoom: return ("createRoom", [:])
        case let .joinRoom(roomId): return ("joinRoom", ["roomId": roomId])
        case .leaveRoom: return ("leaveRoom", [:])
        case let .wordchain(move): return ("wordchain", ["move": Self.move(move)])
        }
    }

    private static func move(_ move: WordchainMove) -> [String: Any] {
        switch move {
        case let .createInviteRace(letters):
            return ["createInviteRace": letters.map { ["letters": $0] } ?? [String: Any]()]
        case let .joinGame(gameId): return ["joinGame": ["gameId": gameId]]
        case let .startGame(letters): return ["startGame": ["letters": letters]]
        case .declineRace: return ["declineRace": [String: Any]()]
        case .leaveGame: return ["leaveGame": [String: Any]()]
        case let .play(word): return ["play": ["word": word]]
        case .retract: return ["retract": [String: Any]()]
        case let .seek(letters): return ["seek": letters.map { ["letters": $0] } ?? [String: Any]()]
        }
    }
}

// MARK: - The room

struct SessionReady: Decodable, Equatable {
    let playerId: String
    /// The room a resumed seat is back in.
    let roomId: String?
}

struct HubTable: Decodable, Equatable {
    let game: String
    let gameId: String
}

struct HubRoomPlayer: Decodable, Equatable {
    let playerId: String
    let connected: Bool
    /// The table they sit at, if any.
    let table: HubTable?
}

struct HubGameSummary: Decodable, Equatable {
    let gameId: String
    /// Absent on a row from before games were named, which is golf's.
    let game: String?
    let status: String
    let playerCount: Int
}

struct HubRoom: Decodable, Equatable {
    let roomId: String
    let players: [HubRoomPlayer]
    let games: [HubGameSummary]
}

// MARK: - The race

enum WordchainPhase: String, Decodable, Equatable {
    /// over: between races; closed: too few seats remain.
    case waiting, racing, over, closed
}

enum WordchainEnding: String, Decodable, Equatable {
    /// finished: a runner reached the target; timeout:
    /// the clock ran out; leave: too few seats stayed.
    case finished, timeout, leave
}

struct WordchainResult: Decodable, Equatable {
    let ending: WordchainEnding
    /// The first finisher in a heads-up race. Regular room races can share a win.
    let winners: [String]
}

struct WordchainRunner: Decodable, Equatable {
    let playerId: String
    /// Steps climbed: words played after the start, the target among them
    /// once finished.
    let words: Int
    let finishedAtMs: Int64?
    let left: Bool
    /// The viewer's own always; everyone's once the race is over.
    let ladder: [String]?
    let wins: Int
    /// Seated, but not in this race.
    var sittingOut: Bool? = nil
}

/// The next race, asked and awaiting answers; the hub settles it.
struct WordchainNextRace: Decodable, Equatable {
    let askedBy: String
    let letters: Int
    /// When silence counts as no (epoch ms); the hub's.
    let expiresAtMs: Int64
    let accepted: [String]
    let declined: [String]
}

/// A quick race's seek, on its table while it waits for a second seat.
struct WordchainSeek: Decodable, Equatable {
    /// Absent is any.
    var letters: Int?
    /// When the pool stops offering it (epoch ms); the hub's.
    let deadlineMs: Int64
    /// Past its deadline unmatched: out of the pool, the seat kept.
    let expired: Bool
}

struct WordchainView: Decodable, Equatable {
    let gameId: String
    let phase: WordchainPhase
    /// The puzzle and its clock (epoch ms); absent while waiting. `par`
    /// counts a shortest ladder's words, both ends included.
    let start: String?
    let target: String?
    let par: Int?
    let startedAtMs: Int64?
    let deadlineMs: Int64?
    /// In the order they joined.
    let runners: [WordchainRunner]
    let result: WordchainResult?
    /// A lone seat racing for practice: nobody wins and nothing is
    /// recorded; a join ends it. Absent from a hub older than practice.
    var practice: Bool? = nil
    /// A shortest ladder, start and target included, once the race is
    /// over. Absent from a hub older than #1732, and for races stored
    /// before puzzles kept one.
    var solution: [String]? = nil
    /// A quick race's table looking for its second seat.
    var seek: WordchainSeek? = nil
    var invite: WordchainInviteRace? = nil
    /// Absent from a hub that starts the next race on one player's tap.
    var nextRace: WordchainNextRace? = nil
    /// Whether the first to finish wins or the fewest steps does. Absent
    /// while waiting, and from an older hub.
    var firstFinishWins: Bool? = nil

    var isPractice: Bool { practice == true }
}

struct WordchainInviteRace: Decodable, Equatable {
    let letters: Int?
}

/// A wordchain update, as much of it as the app acts on.
enum WordchainEvent: Equatable {
    /// gameJoined or gameState: the whole table, as the viewer may see it.
    case view(WordchainView)
    /// The viewer is no longer at the table.
    case left
    /// gameCreated, gameStarted, gameEnded: the next view says it all.
    case other
}

// MARK: - Frames

enum HubFrame: Equatable {
    case sessionReady(SessionReady)
    case roomState(HubRoom)
    case roomLeft(String)
    case commandRejected(String)
    case wordchain(WordchainEvent)
    /// A refusal that ends the stream.
    case refused(exception: String, message: String?)
    /// An event the app has no use for.
    case ignored(String)

    static func decode(_ data: Data) throws -> HubFrame {
        let decoder = JSONDecoder()
        let head = try decoder.decode(Head.self, from: data)
        if let exception = head.exception {
            let body = try decoder.decode(Body<Refusal>.self, from: data)
            return .refused(exception: exception, message: body.payload.message)
        }
        switch head.event {
        case "sessionReady":
            return .sessionReady(try decoder.decode(Body<SessionReady>.self, from: data).payload)
        case "roomState":
            return .roomState(try decoder.decode(Body<HubRoom>.self, from: data).payload)
        case "roomLeft":
            return .roomLeft(try decoder.decode(Body<RoomLeft>.self, from: data).payload.roomId)
        case "commandRejected":
            return .commandRejected(try decoder.decode(Body<Rejected>.self, from: data).payload.reason)
        case "wordchain":
            let update = try decoder.decode(Body<Envelope>.self, from: data).payload.update
            if let view = update.gameJoined?.view ?? update.gameState?.view { return .wordchain(.view(view)) }
            if update.gameLeft != nil { return .wordchain(.left) }
            return .wordchain(.other)
        default:
            return .ignored(head.event ?? "")
        }
    }

    private struct Head: Decodable {
        let event: String?
        let exception: String?
    }

    private struct Body<Payload: Decodable>: Decodable {
        let payload: Payload
    }

    private struct Refusal: Decodable { let message: String? }
    private struct RoomLeft: Decodable { let roomId: String }
    private struct Rejected: Decodable { let reason: String }
    private struct Viewed: Decodable { let view: WordchainView }
    private struct Left: Decodable { let gameId: String }

    private struct Update: Decodable {
        let gameJoined: Viewed?
        let gameState: Viewed?
        let gameLeft: Left?
    }

    private struct Envelope: Decodable { let update: Update }
}
