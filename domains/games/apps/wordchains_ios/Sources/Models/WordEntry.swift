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
        change(to: new, onEdit: {
            game.lastResult = nil
            game.showInvalidShake = false
        }, send: { game.submitWord($0) })
    }

    mutating func change<Result>(
        to new: String,
        limit: Int? = nil,
        onEdit: () -> Void,
        send: (String) -> Result?
    ) -> Result? {
        let replay = submitted
        if new != text { submitted = nil }
        guard new.contains("\n") else {
            if new != text { onEdit() }
            text = limit.map { String(new.prefix($0)) } ?? new
            return nil
        }
        // A keystroke can arrive before the field clears. Text after the
        // submitted word and its newline starts the next word.
        guard new.hasSuffix("\n") else {
            if let replay, text.isEmpty, new.hasPrefix(replay + "\n") {
                return change(to: String(new.dropFirst(replay.count + 1)).replacingOccurrences(of: "\n", with: ""),
                              limit: limit, onEdit: onEdit, send: send)
            }
            return change(to: new.replacingOccurrences(of: "\n", with: ""), limit: limit, onEdit: onEdit, send: send)
        }
        let word = new.replacingOccurrences(of: "\n", with: "")
        if text.isEmpty && word == replay {
            submitted = replay
            return nil
        }
        // A paste can arrive with Return in one edit. Send it as entered so
        // validation can report the wrong length instead of playing a prefix.
        text = word
        return submit(send: send)
    }

    @discardableResult
    mutating func submit(in game: GameState) -> InputResult? {
        submit { game.submitWord($0) }
    }

    @discardableResult
    mutating func submit<Result>(send: (String) -> Result?) -> Result? {
        guard !text.isEmpty, let result = send(text) else { return nil }
        submitted = text
        text = ""
        return result
    }

    mutating func clear() {
        text = ""
        submitted = nil
    }

    mutating func hint(in game: GameState) {
        submitted = nil
        if let next = game.requestHint() { text = next }
    }

    mutating func undo(in game: GameState) {
        game.undo()
        clear()
    }
}
