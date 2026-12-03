import SwiftUI
#if os(iOS)
import UIKit
#endif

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
            message: game.feedbackMessage, feedbackIcon: feedbackIcon, borderColor: borderColor,
            shakeAttempt: shakeAttempt, undo: undo, submit: submit, hint: game.hintsAllowed ? hint : nil
        )
        .onChange(of: fieldText) { _, typed in
            guard typed != entry.text else { return }
            react(to: entry.change(to: typed, in: game))
            // Let SwiftUI finish its edit before writing the cleared field back.
            if fieldText != entry.text { DispatchQueue.main.async { fieldText = entry.text } }
        }
        .onChange(of: game.feedbackMessage) { _, message in
            #if os(iOS)
            if !message.isEmpty { AccessibilityNotification.Announcement(message).post() }
            #endif
        }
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
        default: return "exclamationmark.triangle"
        }
    }

}

/// The pinned word controls shared by solo play and online races.
struct WordEditor: View {
    @Binding var text: String
    let canUndo: Bool
    let canSubmit: Bool
    let message: String
    let feedbackIcon: String
    var messageColor = Theme.errorRed
    var borderColor = Theme.accent
    let shakeAttempt: Int
    let undo: () -> Void
    let submit: () -> Void
    var hint: (() -> Void)? = nil
    @FocusState private var isFocused: Bool

    var body: some View {
        VStack(spacing: 12) {
            // Keep the controls in the same place as feedback appears and disappears.
            ZStack {
                feedbackBanner(" ").hidden().accessibilityHidden(true)
                if !message.isEmpty { feedbackBanner(message) }
            }

            HStack(spacing: 12) {
                control("arrow.uturn.backward", label: "Undo", id: "word-undo", enabled: canUndo,
                        foreground: Theme.accent, background: Theme.accent.opacity(0.12), action: undo)
                textField
                control("arrow.up", label: "Submit", id: "word-submit", enabled: canSubmit,
                        foreground: .white, background: Theme.primaryFill, action: submit)
                if let hint {
                    control("lightbulb.fill", label: "Hint", id: "word-hint", enabled: true,
                            foreground: Theme.hintBlue, background: Theme.hintBlue.opacity(0.12), action: hint)
                }
            }
        }
        .padding(.horizontal, Theme.cardPadding)
        .padding(.vertical, 14)
        .background(Theme.cardBackground.shadow(color: .black.opacity(0.1), radius: 20, y: -8))
    }

    private var textField: some View {
        // The vertical field delivers Return as a newline without dismissing the keyboard.
        TextField("Enter a word...", text: $text, axis: .vertical)
            .lineLimit(1)
            .accessibilityIdentifier("word-input")
            .font(.system(size: 18, weight: .medium, design: .rounded))
            #if os(iOS)
            .textInputAutocapitalization(.never)
            #endif
            .autocorrectionDisabled()
            .focused($isFocused)
            .padding(.horizontal, 16)
            .padding(.vertical, 12)
            .background(RoundedRectangle(cornerRadius: 12).fill(Theme.secondaryBackground))
            .overlay(RoundedRectangle(cornerRadius: 12).stroke(borderColor, lineWidth: isFocused ? 2 : 0))
            .modifier(ShakeEffect(animatableData: CGFloat(shakeAttempt)))
            #if os(iOS)
            .background {
                FocusAfterPresentation { isFocused = true }
                    .allowsHitTesting(false)
                    .accessibilityHidden(true)
            }
            #else
            .onAppear { isFocused = true }
            #endif
    }

    private func control(
        _ symbol: String, label: String, id: String, enabled: Bool,
        foreground: Color, background: Color, action: @escaping () -> Void
    ) -> some View {
        Button(action: action) {
            controlIcon(symbol, foreground: enabled ? foreground : .secondary,
                        background: enabled ? background : Theme.secondaryBackground)
        }
        .disabled(!enabled)
        .buttonStyle(.plain)
        .accessibilityLabel(label)
        .accessibilityIdentifier(id)
    }

    private func controlIcon(_ symbol: String, foreground: Color, background: Color) -> some View {
        Image(systemName: symbol)
            .font(.system(size: 18, weight: .semibold))
            .foregroundStyle(foreground)
            .frame(width: 36, height: 36)
            .background(background, in: Circle())
            .frame(width: 44, height: 44)
            .contentShape(Rectangle())
    }

    private func feedbackBanner(_ message: String) -> some View {
        HStack(spacing: 6) {
            Image(systemName: feedbackIcon)
                .font(.system(size: 13, weight: .semibold))
            Text(message)
                .font(Theme.captionFont)
                .lineLimit(1)
                .minimumScaleFactor(0.8)
                .accessibilityIdentifier("word-feedback")
                .accessibilityAddTraits(.updatesFrequently)
        }
        .foregroundStyle(messageColor)
        .padding(.horizontal, 14)
        .padding(.vertical, 8)
        .background(
            Capsule()
                .fill(messageColor.opacity(0.1))
        )
    }

}

#if os(iOS)
/// Wait for the navigation push before presenting the keyboard.
private struct FocusAfterPresentation: UIViewControllerRepresentable {
    let focus: () -> Void

    func makeUIViewController(context: Context) -> Controller {
        let controller = Controller()
        controller.focus = focus
        return controller
    }

    func updateUIViewController(_ controller: Controller, context: Context) {
        controller.focus = focus
    }

    final class Controller: UIViewController {
        var focus: (() -> Void)?
        private var requestedFocus = false

        override func viewDidAppear(_ animated: Bool) {
            super.viewDidAppear(animated)
            Task { @MainActor [weak self] in
                guard let self, self.viewIfLoaded?.window != nil, !self.requestedFocus else { return }
                self.requestedFocus = true
                self.focus?()
            }
        }
    }
}
#endif
