#if targetEnvironment(simulator)
/// Local hub frames for UI screenshots and smoke tests.
@MainActor
final class RaceRoomUITestTransport: HubTransport {
    var events: HubTransportEvents?

    private let viewer = "rowan"
    private let friend = "alex"
    private let roomCode = "AB12CD"
    private let gameId = "W1"
    private var seated: [String] = []
    private var start: String?
    private var ladder: [String] = []
    private var pendingWord: String?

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
        case .wordchain(.startGame):
            start = "cold"
            showTable(phase: .racing)
        case let .wordchain(.play(word)) where word == "cord":
            pendingWord = word
        case .wordchain(.play):
            events?.frame(.commandRejected("Not in dictionary"))
        case .wordchain(.retract):
            _ = ladder.popLast()
            showTable(phase: .racing)
        case .leaveRoom:
            seated = []
            start = nil
            ladder = []
            pendingWord = nil
            events?.frame(.roomLeft(roomCode))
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
        return HubRoom(roomId: roomCode, players: players, games: games)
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
            par: racing ? 4 : nil, startedAtMs: nil, deadlineMs: nil, runners: runners, result: nil
        )
        events?.frame(.wordchain(.view(view)))
    }
}
#endif
