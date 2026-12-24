import Foundation

// The race said the way the web table says it (muchq.github.io
// src/apps/wordchains/race.ts): a step is a word played after the start,
// the target among them.
enum RaceText {
    /// The hub's par counts both ends of a shortest ladder; in steps it is
    /// one fewer.
    static func parSteps(_ par: Int) -> Int { par - 1 }

    static func steps(_ count: Int) -> String { "\(count) \(count == 1 ? "step" : "steps")" }

    static func you(_ id: String, viewer: String) -> String { id == viewer ? "you" : id }

    /// "alice", "alice and bob", "alice, bob and cy".
    static func list(_ names: [String]) -> String {
        names.count < 2 ? names.first ?? "" : names.dropLast().joined(separator: ", ") + " and " + names.last!
    }

    /// What ended the race and who won it, as the viewer saw it: "alice got
    /// to WARM first, in 5 steps. You were on step 1."
    static func result(_ result: WordchainResult, race: WordchainView, viewer: String) -> String {
        let target = (race.target ?? "the target").uppercased()
        let won = winners(result, race: race, viewer: viewer, target: target)
        switch result.ending {
        case .finished:
            return [won, whereTheyWere(result, race: race, viewer: viewer)].compactMap { $0 }.joined(separator: " ")
        case .timeout:
            return "Time ran out. \(won)"
        case .leave:
            let left = race.runners.filter(\.left).map { you($0.playerId, viewer: viewer) }
            return left.isEmpty ? won : "\(opening(left)) left. \(won)"
        }
    }

    private static func winners(_ result: WordchainResult, race: WordchainView, viewer: String, target: String) -> String {
        guard let first = result.winners.first else { return "Nobody got to \(target)." }
        let how = race.runners.first { $0.playerId == first }.map { ", in \(steps($0.words))" } ?? ""
        let names = opening(result.winners.map { you($0, viewer: viewer) })
        if result.winners.count > 1 { return "\(names) share the win\(how)." }
        let raced = result.ending == .finished && race.firstFinishWins == true
        return raced ? "\(names) got to \(target) first\(how)." : "\(names) won\(how)."
    }

    /// How far the viewer had got when someone else's finish ended it.
    private static func whereTheyWere(_ result: WordchainResult, race: WordchainView, viewer: String) -> String? {
        guard race.firstFinishWins == true, !result.winners.contains(viewer),
              let me = race.runners.first(where: { $0.playerId == viewer }),
              me.sittingOut != true, me.finishedAtMs == nil else { return nil }
        return me.words == 0 ? "You hadn’t started." : "You were on step \(me.words)."
    }

    /// Names to open a sentence. Only "you" is capitalized: a player's id is
    /// as they chose it.
    private static func opening(_ names: [String]) -> String {
        list(names.first == "you" ? ["You"] + names.dropFirst() : names)
    }

    /// What decides a race; unsaid by an older hub.
    static func rule(firstFinishWins: Bool?) -> String? {
        firstFinishWins.map {
            $0 ? "First to finish wins." : "Fewest steps wins. Ties go to the faster finish."
        }
    }

    /// One runner's race, once it is over: "Finished in 0:42 · 6 steps, 2 over par".
    static func outcome(_ runner: WordchainRunner, in race: WordchainView) -> String {
        if runner.sittingOut == true { return "Sat this one out" }
        guard let finished = runner.finishedAtMs else {
            return "\(runner.left ? "Left" : "Didn’t finish") · \(steps(runner.words))"
        }
        var line = "Finished"
        if let started = race.startedAtMs {
            let seconds = max(0, finished - started) / 1000
            line += String(format: " in %d:%02d", seconds / 60, seconds % 60)
        }
        line += " · \(steps(runner.words))"
        if let par = race.par {
            let over = runner.words - parSteps(par)
            line += over > 0 ? ", \(over) over par" : ", on par"
        }
        return runner.left ? line + " · left" : line
    }

    static func score(wins: Int) -> String { "\(wins) \(wins == 1 ? "win" : "wins") so far" }

    /// A practice race, said against par: there is nobody to beat, whatever
    /// the hub's result lists.
    static func practice(_ result: WordchainResult, runners: [WordchainRunner], viewer: String, par: Int?) -> String {
        guard let me = runners.first(where: { $0.playerId == viewer }), me.finishedAtMs != nil else {
            return result.ending == .timeout ? "Time ran out." : "Not finished."
        }
        let finished = "You finished in \(steps(me.words))"
        guard let par else { return finished + "." }
        let target = parSteps(par)
        return me.words <= target ? finished + ": on par." : finished + "; par is \(target)."
    }

    /// m:ss left, never below zero.
    static func clock(msLeft: Int64) -> String {
        let seconds = max(0, (msLeft + 999) / 1000)
        return String(format: "%d:%02d", seconds / 60, seconds % 60)
    }
}
