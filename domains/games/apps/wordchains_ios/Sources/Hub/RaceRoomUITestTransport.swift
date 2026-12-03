#if targetEnvironment(simulator)
import Foundation

/// Local hub frames for UI screenshots and smoke tests.
@MainActor
final class RaceRoomUITestTransport: HubTransport {
    var events: HubTransportEvents?

    private let viewer = "rowan"
    private let friend = "alex"
    private let roomCode = "AB12"
    private let gameId = "W1"
    private var seated: [String] = []
    private var start: String?
    private var ladder: [String] = []
    private var pendingWord: String?
    private var quickRaceStart: Int64?
    private let quickRungs = ["cord", "card", "ward", "word", "wore", "worn", "warn"]

    func connect() {
        events?.status(.connected)
        events?.frame(.sessionReady(SessionReady(playerId: viewer, roomId: nil)))
    }

    func disconnect() { events?.status(.idle) }
    func resume() {
        guard start != nil else { return }
        if let pendingWord {
            ladder.append(pendingWord)
            self.pendingWord = nil
        } else {
            // The test can advance the server to a new race while the app is backgrounded.
            start = "cool"
            ladder = []
        }
        showTable(phase: .racing)
    }

    func send(_ command: HubCommand) {
        switch command {
        case .createRoom:
            events?.frame(.roomState(room(seated: [])))
        case let .joinRoom(code) where code == roomCode:
            events?.frame(.roomState(room(seated: [friend])))
        case .wordchain(.createGame):
            seat([viewer])
        case let .wordchain(.joinGame(id)) where id == gameId:
            seat([friend, viewer])
        case .wordchain(.seek):
            seated = [friend, viewer]
            start = "cold"
            quickRaceStart = Int64(Date.now.timeIntervalSince1970 * 1000) - 1_000
            events?.frame(.roomState(room(seated: seated)))
            showTable(phase: .racing)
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
            quickRaceStart = nil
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

    private func seat(_ players: [String]) {
        seated = players
        showTable(phase: .waiting)
        events?.frame(.roomState(room(seated: seated)))
    }

    private func showTable(phase: WordchainPhase) {
        let runners = seated.map {
            let words = $0 == viewer ? ladder : []
            return WordchainRunner(playerId: $0, words: words.count, finishedAtMs: nil, left: false, ladder: words, wins: 0)
        }
        let racing = phase == .racing
        let view = WordchainView(
            gameId: gameId, phase: phase, start: racing ? start : nil, target: racing ? "warm" : nil,
            par: racing ? 4 : nil, startedAtMs: quickRaceStart,
            deadlineMs: quickRaceStart.map { $0 + 180_000 }, runners: runners, result: nil
        )
        events?.frame(.wordchain(.view(view)))
    }
}
#endif
