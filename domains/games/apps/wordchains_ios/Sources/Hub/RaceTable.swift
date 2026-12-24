import Foundation

/// The next race as the viewer stands to it.
enum RaceInvitation: Equatable {
    /// Someone else asked, and the viewer has not answered.
    case asked(by: String, letters: Int)
    /// The viewer is in; these have not answered.
    case waiting(for: [String])
    case declined

    var text: String {
        switch self {
        case let .asked(by, letters): return "\(by) wants another race, with \(letters) letters."
        case let .waiting(names): return "Waiting for \(RaceText.list(names))…"
        case .declined: return "You’re sitting this one out."
        }
    }
}

/// What the race table screen decides, from the hub's view and who is
/// looking: what to say, what the start button starts, when the typed word
/// clears. RaceTableView only draws it.
struct RaceTable {
    let view: WordchainView
    let viewer: String

    var me: WordchainRunner? { view.runners.first { $0.playerId == viewer } }
    var ladder: [String] { me?.ladder ?? [] }
    var racing: Bool { view.phase == .racing }
    /// Seated and still climbing this race.
    var climbing: Bool { racing && me != nil && !sittingOut && me?.finishedAtMs == nil }
    var sittingOut: Bool { me?.sittingOut == true }
    /// A seat that left keeps its runner but is no company.
    var seated: Int { view.runners.filter { !$0.left }.count }

    var showsWins: Bool { !view.isPractice }

    /// Alone, a start is practice (#1730); with company, a race.
    var startLabel: String {
        if seated < 2 { return view.phase == .over ? "Practice again" : "Practice" }
        return view.phase == .over ? "Next race" : "Start the race"
    }

    /// The next race offers the last one's letters.
    var lastLetters: Int? { view.start?.count }

    var invitation: RaceInvitation? {
        guard let next = view.nextRace, let me, !me.left else { return nil }
        if next.declined.contains(viewer) { return .declined }
        guard next.accepted.contains(viewer) else { return .asked(by: next.askedBy, letters: next.letters) }
        return .waiting(for: view.runners.filter { !$0.left }.map(\.playerId)
            .filter { !next.accepted.contains($0) && !next.declined.contains($0) })
    }

    var askedForNextRace: Bool { view.nextRace?.askedBy == viewer }

    /// The asker takes the invitation back; anyone else who accepted only
    /// gives up their own place in it.
    var withdrawLabel: String { askedForNextRace ? "Cancel" : "Sit this one out" }

    /// Told to a player who was waiting when the invitation went and no
    /// race came of it.
    func invitationEnded(since previous: WordchainView) -> String? {
        guard view.phase == .over, view.nextRace == nil,
              case .waiting = RaceTable(view: previous, viewer: viewer).invitation else { return nil }
        return "No race this time."
    }

    var hint: String? {
        if invitation != nil { return nil }
        switch view.phase {
        case .waiting:
            return seated < 2 ? "Practice alone, or wait for someone to join." : "Start when everyone’s here."
        case .racing where sittingOut:
            return "You’re sitting this one out."
        case .racing where climbing && view.isPractice:
            return "Practice: one letter at a time. Anyone who joins ends it."
        case .racing where climbing:
            return "One letter at a time, every rung a word."
        case .racing where me != nil:
            return "You reached \(view.target ?? "") in \(RaceText.steps(ladder.count)). Waiting for the others."
        case .over where view.isPractice:
            return "Practice again, or wait for someone to join."
        case .over:
            return "Up for another?"
        default:
            return nil
        }
    }

    /// A practice race has nobody to beat; a real one, a winner.
    func said(_ result: WordchainResult) -> String {
        view.isPractice
            ? RaceText.practice(result, runners: view.runners, viewer: viewer, par: view.par)
            : RaceText.result(result, race: view, viewer: viewer)
    }

    /// Only changes to the viewer's climb within the same race make a rung sound.
    func sounds(since previous: WordchainView) -> [GameSound] {
        guard previous.phase == .racing, previous.gameId == view.gameId,
              previous.startedAtMs == view.startedAtMs,
              let before = RaceTable(view: previous, viewer: viewer).me,
              let after = me else { return [] }

        var sounds: [GameSound] = []
        if after.words > before.words {
            sounds.append(after.finishedAtMs == nil ? .step(after.words) : .target(after.words))
        } else if let cue = GameSound.takeback(from: before.words, to: after.words) {
            sounds.append(cue)
        }
        if previous.result == nil, let result = view.result {
            if !view.isPractice, result.winners.contains(viewer) {
                sounds.append(result.winners.count > 1 ? .sharedWin : .win)
            } else if result.ending == .timeout {
                sounds.append(.timeout)
            } else if result.ending == .finished, !view.isPractice {
                sounds.append(.raceFinished)
            }
        }
        return sounds
    }

    /// A shortest ladder to show once the race is over: never while it
    /// runs, since it would show the way.
    var solution: [String]? {
        guard !racing, let ladder = view.solution, !ladder.isEmpty else { return nil }
        return ladder
    }

    /// Names the race in play, so a ladder shown for one hides at the next.
    var raceKey: String { "\(view.start ?? "")|\(view.target ?? "")|\(view.startedAtMs ?? 0)" }

    /// A previous refusal expires when the race changes or the viewer's
    /// ladder advances or retreats.
    var noticeKey: String { "\(raceKey)#\(ladder.count)" }

    /// Leaving a race in play gives it up, so it is asked twice.
    var asksBeforeLeaving: Bool { racing && me != nil && !sittingOut }
}
