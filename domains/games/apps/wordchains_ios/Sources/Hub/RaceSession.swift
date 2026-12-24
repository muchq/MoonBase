import Foundation
import Observation

/// Everything the race screens show, as the hub's frames leave it. Pure:
/// each frame in, the next state out.
struct RaceState: Equatable {
    enum RoomRequest: Equatable { case create, join, leave }
    var roomRequest: RoomRequest?
    var playerId: String?
    private(set) var roomId: String?
    var room: HubRoom?
    var table: WordchainView?
    /// A word or a retract sent and not yet answered.
    var sending = false
    /// A table asked for and not yet arrived.
    var opening = false
    /// The last thing to tell the player, including the reason for a refusal.
    var notice: String?
    /// Counts refused word actions, even when the reason stays the same.
    private(set) var wordRefusals = 0
    /// The letters the last quick race sought; nil for any.
    var seekLetters: Int?
    /// The letters chosen for a race created in a friend room.
    var inviteLetters: Int?

    /// In the hub's quick race pool, rather than a room of one's own.
    var inQuickRace: Bool { room?.roomId == HubEndpoints.quickRoomId }

    /// The room's race tables, in the hub's order.
    var raceTables: [HubGameSummary] { room?.games.filter { $0.game == "wordchain" } ?? [] }

    /// The public hub can host several games in a room. The iOS room
    /// takes the first race with an open seat instead of listing games.
    var availableRace: HubGameSummary? {
        raceTables.first { $0.status == "waiting" && $0.playerCount < 4 }
    }

    var raceEntryBlocked: Bool { !raceTables.isEmpty && availableRace == nil }

    var roomSeat: HubTable? {
        room?.players.first { $0.playerId == playerId }?.table
    }

    mutating func apply(_ frame: HubFrame) {
        switch frame {
        case let .sessionReady(ready):
            playerId = ready.playerId
            roomId = ready.roomId
            roomRequest = nil
            notice = nil
            // A seat that survived the drop comes back as its own
            // gameJoined; one that didn't sends nothing.
            table = nil
            settle()
            if ready.roomId != room?.roomId { room = nil }
        case let .roomState(next):
            roomId = next.roomId
            room = next
            if roomRequest != .leave { roomRequest = nil }
        case .roomLeft:
            roomRequest = nil
            notice = nil
            roomId = nil
            room = nil
            table = nil
            settle()
        case let .commandRejected(reason):
            reject(reason, word: sending)
            roomRequest = nil
            settle()
        case let .wordchain(.view(view)):
            // A broadcast about another runner can arrive before the hub
            // answers our word. Keep waiting while our own rung is unchanged.
            if sending, let previous = table, let playerId, view.phase == .racing,
               view.gameId == previous.gameId, view.startedAtMs == previous.startedAtMs,
               let ownWords = view.runners.first(where: { $0.playerId == playerId })?.words,
               ownWords == previous.runners.first(where: { $0.playerId == playerId })?.words {
                opening = false
            } else {
                settle()
            }
            table = view
        case .wordchain(.left):
            table = nil
            settle()
        case .wordchain(.other), .ignored, .refused:
            break
        }
    }

    mutating func settle() {
        sending = false
        opening = false
    }

    mutating func reject(_ reason: String, word: Bool) {
        notice = reason
        if word { wordRefusals += 1 }
    }
}

enum HubConnection: Equatable {
    case idle
    case connecting
    case connected
    /// The hub refused the stream, or reconnecting gave up.
    case lost(String)
    /// This app is older than the hub races with: only an update helps.
    case outdated
}

/// How a transport reports back to its session.
struct HubTransportEvents {
    let status: (HubConnection) -> Void
    let frame: (HubFrame) -> Void
    let sendFailed: () -> Void
}

/// The hub's stream as the session sees it: dial, hang up, send. The real
/// one is HubSocket; tests use a fake.
@MainActor
protocol HubTransport: AnyObject {
    var events: HubTransportEvents? { get set }
    func connect()
    func disconnect()
    func resume()
    func send(_ command: HubCommand)
}

/// The race client: what the player does, sent to the hub, and what the hub
/// sends back, held for the views.
@MainActor
@Observable
final class RaceSession {
    enum ExitState: Equatable { case active, leaving, finished }

    private static let leaveTimeout: Duration = .seconds(2)

    private(set) var state = RaceState()
    private(set) var connection: HubConnection = .idle
    private(set) var exitState: ExitState = .active
    private let transport: HubTransport
    private let sleepForLeave: @MainActor (Duration) async throws -> Void
    @ObservationIgnored private var leaveTimeoutTask: Task<Void, Never>?

    init(
        transport: HubTransport,
        sleepForLeave: @escaping @MainActor (Duration) async throws -> Void = { try await Task.sleep(for: $0) }
    ) {
        self.transport = transport
        self.sleepForLeave = sleepForLeave
        transport.events = HubTransportEvents(
            status: { [weak self] status in
                guard let self else { return }
                self.connection = status
                // What was asked for on a stream that dropped never reached
                // the hub: nothing waits on its answer.
                if status != .connected { self.resetRequests() }
            },
            frame: { [weak self] frame in self?.receive(frame) },
            sendFailed: { [weak self] in
                // Never reached the hub: nothing waits on its answer.
                self?.resetRequests()
                self?.state.notice = "Not sent: reconnecting"
            }
        )
    }

    // A refusal that ends the stream reaches the player as the transport's
    // status; the state has nothing to do with it.
    private func receive(_ frame: HubFrame) {
        if exitState != .active {
            if exitState == .leaving { receiveWhileLeaving(frame) }
            return
        }
        let roomWasCreated = state.roomRequest == .create
        state.apply(frame)
        // After a failed command, leave retrying to the player. Room
        // broadcasts can arrive before the conditions for joining change.
        if case .roomState = frame, state.table == nil, state.notice == nil {
            enterFriendRace(createIfEmpty: roomWasCreated)
        }
    }

    private func resetRequests() {
        state.roomRequest = nil
        state.settle()
    }

    func connect() {
        if exitState == .finished {
            state = RaceState()
            exitState = .active
        }
        transport.connect()
    }
    func disconnect() { transport.disconnect() }
    /// Back in the foreground; see Dialer.resume.
    func resume() { transport.resume() }
    func dismissNotice() { state.notice = nil }

    func leaveForMenu() {
        guard exitState == .active else { return }
        guard state.roomId != nil || state.roomRequest != nil || state.opening || state.table != nil else {
            finishLeaving()
            return
        }
        exitState = .leaving
        leaveTimeoutTask = Task { [weak self, sleepForLeave] in
            do {
                try await sleepForLeave(Self.leaveTimeout)
                try Task.checkCancellation()
                self?.finishLeaving()
            } catch {}
        }
        switch connection {
        case .connected:
            if state.roomRequest != .leave { transport.send(.leaveRoom) }
        case .connecting:
            break
        case .idle, .lost:
            transport.connect()
        case .outdated:
            finishLeaving()
        }
    }

    /// Acknowledgement lets navigation tear down the socket after the hub
    /// releases the seat. The timeout lets Back complete if no reply arrives.
    private func receiveWhileLeaving(_ frame: HubFrame) {
        switch frame {
        case let .sessionReady(ready):
            if ready.roomId != nil { transport.send(.leaveRoom) } else { finishLeaving() }
        case .roomLeft:
            // Keep the race visible while Back animates to the menu.
            finishLeaving()
        default:
            break
        }
    }

    private func finishLeaving() {
        leaveTimeoutTask?.cancel()
        leaveTimeoutTask = nil
        exitState = .finished
    }

    // MARK: - The room

    func createRoom(letters: Int? = nil) {
        requestRoom(.create, command: .createRoom, inviteLetters: letters)
    }

    /// Room codes are typed as the web lobby shows them.
    func joinRoom(_ code: String) {
        let roomId = code.trimmingCharacters(in: .whitespacesAndNewlines).uppercased()
        guard !roomId.isEmpty else {
            state.notice = "Enter a room code"
            return
        }
        requestRoom(.join, command: .joinRoom(roomId))
    }

    func leaveRoom() { requestRoom(.leave, command: .leaveRoom) }

    private func requestRoom(
        _ request: RaceState.RoomRequest, command: HubCommand, inviteLetters: Int? = nil
    ) {
        guard connection == .connected, state.roomRequest == nil else { return }
        if request == .create { state.inviteLetters = inviteLetters }
        state.roomRequest = request
        state.notice = nil
        transport.send(command)
    }

    // MARK: - The table

    func prepareRace() {
        if state.inQuickRace {
            seek(letters: state.seekLetters)
        } else {
            enterFriendRace(createIfEmpty: true)
        }
    }

    private func enterFriendRace(createIfEmpty: Bool) {
        guard connection == .connected, state.room != nil, !state.inQuickRace,
              state.roomRequest == nil, !state.opening, state.roomSeat == nil,
              state.table == nil || state.table?.phase == .closed else { return }

        let command: WordchainMove
        if let race = state.availableRace {
            command = .joinGame(race.gameId)
        } else if createIfEmpty, state.raceTables.isEmpty {
            command = .createInviteRace(letters: state.inviteLetters)
        } else {
            return
        }

        state.notice = nil
        state.opening = true
        transport.send(.wordchain(command))
    }

    /// A quick race on these letters, or any; the hub seats the player in
    /// its pool. From one's own expired seek, it looks again.
    func seek(letters: Int?) {
        guard connection == .connected, state.roomRequest == nil, !state.opening else { return }
        state.notice = nil
        state.seekLetters = letters
        state.opening = true
        transport.send(.wordchain(.seek(letters: letters)))
    }

    func start(letters: Int) { transport.send(.wordchain(.startGame(letters: letters))) }

    func declineRace() { transport.send(.wordchain(.declineRace)) }

    /// Whether the submission was handled and the editor can clear it.
    @discardableResult
    func play(_ typed: String) -> Bool {
        let word = typed.trimmingCharacters(in: .whitespacesAndNewlines).lowercased()
        guard connection == .connected, !state.sending, !word.isEmpty,
              let letters = state.table?.start?.count else { return false }
        guard word.count == letters else {
            state.reject("Must be \(letters) letters", word: true)
            return true
        }
        guard word.allSatisfy({ $0.isASCII && $0.isLetter }) else {
            state.reject("Use letters A–Z", word: true)
            return true
        }
        state.sending = true
        transport.send(.wordchain(.play(word)))
        return true
    }

    func retract() {
        state.sending = true
        transport.send(.wordchain(.retract))
    }
}

/// The ceiling of each wait: doubling from half a second to thirty, ten
/// times, inside the hub's 5-minute reconnect grace.
struct ReconnectPolicy {
    static let base: TimeInterval = 0.5
    static let cap: TimeInterval = 30
    static let attempts = 10
    /// A connection admitted this long ago has held: its drop starts over.
    static let stable: TimeInterval = 30
    private var tried = 0

    /// The ceiling of the next wait, or nil once it is time to give up.
    mutating func next() -> TimeInterval? {
        guard tried < Self.attempts else { return nil }
        defer { tried += 1 }
        return min(Self.cap, Self.base * pow(2, Double(tried)))
    }

    mutating func reset() { tried = 0 }
}
