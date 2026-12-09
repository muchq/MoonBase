import SwiftUI

struct WordInputView: View {
    @Bindable var game: GameState
    @State private var entry = WordEntry()
    @State private var fieldText = ""
    @State private var shakeAttempt = 0
    @Environment(\.gameFeedback) private var feedback

    private var motion: Animation? { feedback.reduceMotion ? nil : Theme.quickSpring }

    var body: some View {
        WordEditor(
            text: $fieldText, canUndo: game.canUndo, canSubmit: !entry.text.isEmpty,
            message: game.feedbackMessage, feedbackIcon: feedbackIcon,
            messageColor: game.lastResult == .skipped ? Theme.warningOrange : Theme.errorRed, borderColor: borderColor,
            shakeAttempt: shakeAttempt, onType: edit, undo: undo, submit: submit, hint: game.hintsAllowed ? hint : nil,
            skip: game.currentMode == .timeAttack ? skip : nil, canSkip: game.canSkip
        )
        .onChange(of: game.feedbackMessage) { _, message in announce(message) }
    }

    private func edit(_ typed: String) -> String {
        guard typed != entry.text else { return typed }
        react(to: entry.change(to: typed, in: game))
        return entry.text
    }

    private func undo() {
        let previousSteps = game.stepsTaken
        withAnimation(motion) { entry.undo(in: game) }
        fieldText = entry.text
        if let cue = GameSound.takeback(from: previousSteps, to: game.stepsTaken) {
            feedback.play([cue])
        }
    }

    private func submit() {
        react(to: entry.submit(in: game))
        fieldText = entry.text
    }

    private func hint() {
        withAnimation(motion) { entry.hint(in: game) }
        fieldText = entry.text
    }

    private func skip() {
        let before = game.feedbackMessage
        var skipped = false
        withAnimation(motion) {
            skipped = game.skip()
            if skipped { entry = WordEntry() }
        }
        fieldText = entry.text
        // A second skip in a row leaves the message as it was, unannounced.
        if skipped && game.feedbackMessage == before { announce(before) }
    }

    private func announce(_ message: String) {
        #if os(iOS)
        if !message.isEmpty { AccessibilityNotification.Announcement(message).post() }
        #endif
    }

    private func react(to result: InputResult?) {
        guard let cue = GameSound.cue(for: result, steps: game.stepsTaken) else { return }
        feedback.play([cue])
        if cue == .refusal && !feedback.reduceMotion {
            withAnimation(Theme.quickSpring) { shakeAttempt += 1 }
        }
    }

    private var borderColor: Color {
        switch game.lastResult {
        case .notInDictionary, .notOneLetterAway, .alreadyUsed, .wrongLength:
            return Theme.errorRed
        case .valid:
            return Theme.chainStart
        default:
            return Theme.accent
        }
    }

    private var feedbackIcon: String {
        switch game.lastResult {
        case .notInDictionary: return "book.closed"
        case .notOneLetterAway: return "1.circle"
        case .alreadyUsed: return "arrow.uturn.backward"
        case .wrongLength: return "ruler"
        case .noRoute: return "lightbulb.slash"
        case .skipped: return "forward.end"
        default: return "exclamationmark.triangle"
        }
    }

}
