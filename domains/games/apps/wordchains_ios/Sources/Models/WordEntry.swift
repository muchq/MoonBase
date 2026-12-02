import Foundation

/// What the player has typed, and how typing drives the game. The view feeds
/// every edit of a multi-line field to `change(to:in:)`: Return arrives as a
/// trailing newline, which submits instead of dismissing the keyboard.
struct WordEntry {
    private(set) var text = ""
    /// The last submitted word until the next edit, hint, or undo. The field
    /// can replay a Return after the text has cleared.
    private var submitted: String?

    /// Returns the submit result when the change was a Return, else nil.
    @discardableResult
    mutating func change(to new: String, in game: GameState) -> InputResult? {
        let replay = submitted
        if new != text { submitted = nil }
        guard new.contains("\n") else {
            if new != text {
                game.lastResult = nil
                game.showInvalidShake = false
            }
            text = new
            return nil
        }
        // A keystroke can arrive before the field clears. Text after the
        // submitted word and its newline starts the next word.
        guard new.hasSuffix("\n") else {
            if let replay, text.isEmpty, new.hasPrefix(replay + "\n") {
                return change(to: String(new.dropFirst(replay.count + 1)).replacingOccurrences(of: "\n", with: ""), in: game)
            }
            return change(to: new.replacingOccurrences(of: "\n", with: ""), in: game)
        }
        let word = new.replacingOccurrences(of: "\n", with: "")
        if text.isEmpty && word == replay {
            submitted = replay
            return nil
        }
        text = word
        return submit(in: game)
    }

    @discardableResult
    mutating func submit(in game: GameState) -> InputResult? {
        guard !text.isEmpty else { return nil }
        let word = text
        text = ""
        submitted = word
        return game.submitWord(word)
    }

    mutating func hint(in game: GameState) {
        submitted = nil
        if let next = game.requestHint() { text = next }
    }

    mutating func undo(in game: GameState) {
        submitted = nil
        game.undo()
        text = ""
    }
}
