#if targetEnvironment(simulator)
import Foundation

/// Local hub frames for UI screenshots and smoke tests.
@MainActor
final class RaceRoomUITestTransport: HubTransport {
    var events: HubTransportEvents?

    /// As if the hub's minimum were above this build.
    private let outdated: Bool
    private let viewer = "rowan"
    private let friend = "alex"
    private let roomCode = "AB12"
    private let gameId = "W1"
    private var seated: [String] = []
    private var start: String?
    private var ladder: [String] = []
    private var pendingWord: String?
    private var quickRaceStart: Int64?
    private var friendRaceStart: Int64?
    private var finished = false
    private var askedBy: String?
    private let quickRungs = ["cord", "card", "ward", "word", "wore", "worn", "warn"]

    init(outdated: Bool = false) { self.outdated = outdated }

    func connect() {
        if outdated {
            events?.status(.outdated)
            return
        }
        events?.status(.connected)
        events?.frame(.sessionReady(SessionReady(playerId: viewer, roomId: nil)))
    }

    func disconnect() { events?.status(.idle) }
    func resume() {
        guard start != nil else { return }
        if let pendingWord {
            ladder.append(pendingWord)
            self.pendingWord = nil
        } else if start == "cool", !finished {
            finished = true
            showTable(phase: .over)
            return
        } else if finished {
            // The friend agrees to the next race, behind a countdown.
            finished = false
            askedBy = nil
            start = "cold"
            ladder = []
            friendRaceStart = Int64(Date.now.timeIntervalSince1970 * 1000) + 3_000
        } else {
            // The test can advance the server to a new race while the app is backgrounded.
            start = "cool"
            ladder = []
            friendRaceStart = Int64(Date.now.timeIntervalSince1970 * 1000) - 1_000
        }
        showTable(phase: .racing)
    }

    func send(_ command: HubCommand) {
        switch command {
        case .createRoom:
            events?.frame(.roomState(room(seated: [])))
        case let .joinRoom(code) where code == roomCode:
            events?.frame(.roomState(room(seated: [friend])))
        case let .wordchain(.createInviteRace(letters)):
            seat([viewer], invite: WordchainInviteRace(letters: letters))
        case let .wordchain(.joinGame(id)) where id == gameId:
            seat([friend, viewer], invite: WordchainInviteRace(letters: nil))
            start = "cold"
            friendRaceStart = Int64(Date.now.timeIntervalSince1970 * 1000) + 3_000
            showTable(phase: .racing)
        case .wordchain(.seek):
            seated = [friend, viewer]
            start = "cold"
            quickRaceStart = Int64(Date.now.timeIntervalSince1970 * 1000) - 1_000
            events?.frame(.roomState(room(seated: seated)))
            showTable(phase: .racing)
        case .wordchain(.startGame) where finished:
            askedBy = viewer
            showTable(phase: .over)
        case .wordchain(.declineRace):
            // Withdraw your own, and the friend asks instead.
            askedBy = askedBy == viewer ? friend : nil
            showTable(phase: .over)
        case .wordchain(.startGame):
            start = "cold"
            showTable(phase: .racing)
        case let .wordchain(.play(word)) where quickRaceStart != nil:
            if quickRungs.dropFirst(ladder.count).first == word {
                ladder.append(word)
                showTable(phase: .racing)
            } else {
                events?.frame(.commandRejected("Not in dictionary"))
            }
        case let .wordchain(.play(word)) where word == "cord":
            pendingWord = word
        case .wordchain(.play):
            events?.frame(.commandRejected("Not in dictionary"))
        case .wordchain(.retract):
            _ = ladder.popLast()
            showTable(phase: .racing)
        case .leaveRoom:
            let leftRoom = quickRaceStart == nil ? roomCode : HubEndpoints.quickRoomId
            seated = []
            start = nil
            ladder = []
            pendingWord = nil
            finished = false
            askedBy = nil
            quickRaceStart = nil
            friendRaceStart = nil
            events?.frame(.roomLeft(leftRoom))
        default:
            break
        }
    }

    private func room(seated: [String]) -> HubRoom {
        let seat = HubTable(game: "wordchain", gameId: gameId)
        let players = (seated.contains(friend) ? [friend, viewer] : [viewer]).map { id in
            HubRoomPlayer(playerId: id, connected: true, table: seated.contains(id) ? seat : nil)
        }
        let games = seated.isEmpty ? [] : [
            HubGameSummary(gameId: gameId, game: "wordchain", status: "waiting", playerCount: seated.count)
        ]
        return HubRoom(roomId: quickRaceStart == nil ? roomCode : HubEndpoints.quickRoomId,
                       players: players, games: games)
    }

    private func seat(_ players: [String], invite: WordchainInviteRace) {
        seated = players
        showTable(phase: .waiting, invite: invite)
        events?.frame(.roomState(room(seated: seated)))
    }

    private func showTable(phase: WordchainPhase, invite: WordchainInviteRace? = nil) {
        let over = phase == .over
        let started = quickRaceStart ?? friendRaceStart
        let runners = seated.map {
            let won = over && $0 == friend
            let words = $0 == viewer ? ladder : won ? ["coal", "coat", "cost", "cast", "cart", "wart", "warm"] : []
            return WordchainRunner(playerId: $0, words: words.count,
                                   finishedAtMs: won ? started.map { $0 + 10_000 } : nil,
                                   left: false, ladder: words, wins: won ? 1 : 0)
        }
        let hasPuzzle = phase == .racing || over
        var view = WordchainView(
            gameId: gameId, phase: phase, start: hasPuzzle ? start : nil, target: hasPuzzle ? "warm" : nil,
            par: hasPuzzle ? 4 : nil, startedAtMs: started,
            deadlineMs: started.map { $0 + 180_000 }, runners: runners,
            result: over ? WordchainResult(ending: .finished, winners: [friend]) : nil, invite: invite
        )
        view.firstFinishWins = hasPuzzle ? true : nil
        view.nextRace = askedBy.map {
            WordchainNextRace(askedBy: $0, letters: 5,
                              expiresAtMs: Int64(Date.now.timeIntervalSince1970 * 1000) + 30_000,
                              accepted: [$0], declined: [])
        }
        events?.frame(.wordchain(.view(view)))
    }
}
#endif
