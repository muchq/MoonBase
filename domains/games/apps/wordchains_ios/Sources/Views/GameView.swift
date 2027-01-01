import SwiftUI

struct GameView: View {
    @Bindable var game: GameState
    @Environment(\.dismiss) private var dismiss
    @State private var showResults = false
    @State private var now = Date.now
    @Environment(\.gameFeedback) private var feedback
    @Environment(\.scenePhase) private var scenePhase

    private var isTimeAttack: Bool { game.currentMode == .timeAttack }
    private var reduceMotion: Bool { feedback.reduceMotion }
    private var menuPlacement: ToolbarItemPlacement {
        #if os(iOS)
        .topBarLeading
        #else
        .navigation
        #endif
    }

    var body: some View {
        ZStack {
            Theme.secondaryBackground.ignoresSafeArea()

            if let summary = game.timeAttackSummary {
                TimeAttackSummaryView(
                    summary: summary,
                    difficulty: game.difficulty,
                    chains: game.timeAttack?.chains ?? [],
                    onReplay: { game.startNewGame(mode: .timeAttack, difficulty: game.difficulty) },
                    onMenu: { dismiss() }
                )
                .transition(.opacity)
            } else if !isTimeAttack && game.isComplete && showResults {
                ResultsView(
                    result: game.puzzleResult,
                    bestPath: game.graph.flatMap(game.puzzleResult.bestPath(in:)),
                    streak: game.streak,
                    onNewGame: {
                        withAnimation(reduceMotion ? nil : Theme.springAnimation) {
                            if game.startNewGame(mode: game.currentMode, difficulty: game.difficulty) {
                                showResults = false
                            }
                        }
                    },
                    onMenu: {
                        dismiss()
                    }
                )
                .transition(reduceMotion ? .opacity : .opacity.combined(with: .move(edge: .trailing)))
            } else {
                gameContent
                    .toolbar(.hidden, for: .automatic)
                    .transition(reduceMotion ? .opacity : .opacity.combined(with: .move(edge: .leading)))
            }
        }
        .navigationBarBackButtonHidden(true)
        .toolbar {
            ToolbarItem(placement: menuPlacement) {
                Button {
                    dismiss()
                } label: {
                    Image(systemName: "chevron.backward")
                }
                .accessibilityLabel("Back to menu")
                .accessibilityIdentifier("game-menu")
            }
        }
        // One clock for the sprint: suspension pauses this loop, not the
        // deadline, and the first tick back settles what time it is. A
        // sprint left mid-way stops here, unrecorded.
        .task(id: game.timeAttack?.deadline) {
            while game.timeAttack != nil, game.timeAttackSummary == nil, !Task.isCancelled {
                game.tick()
                try? await Task.sleep(for: .milliseconds(200))
            }
        }
        .onChange(of: scenePhase) { _, phase in
            if phase == .active { now = .now }
        }
        .onReceive(NotificationCenter.default.publisher(for: .NSCalendarDayChanged)) { _ in now = .now }
        .onReceive(NotificationCenter.default.publisher(for: .NSSystemTimeZoneDidChange)) { _ in now = .now }
        #if targetEnvironment(simulator)
        .onChange(of: scenePhase) { _, phase in
            // Let the UI test reach the normal deadline when it sends the app to the background.
            if phase == .background,
               ProcessInfo.processInfo.arguments.contains("-expireSprintInBackground"),
               let deadline = game.timeAttack?.deadline {
                game.tick(now: deadline)
            }
        }
        #endif
        .onChange(of: game.timeAttack?.solved) { old, new in
            if let old, let new, new > old { celebrateSolve() }
        }
        .onChange(of: game.isComplete) {
            if game.isComplete && !isTimeAttack {
                DispatchQueue.main.asyncAfter(deadline: .now() + 0.5) {
                    withAnimation(reduceMotion ? nil : Theme.springAnimation) {
                        showResults = true
                    }
                }
            }
        }
    }

    // MARK: - Game Content

    private var gameContent: some View {
        VStack(spacing: 0) {
            PuzzleHeader(start: game.currentPuzzle?.start, target: game.currentPuzzle?.target,
                         difficulty: game.difficulty, mode: game.currentMode.rawValue, steps: game.stepsTaken,
                         backIdentifier: "game-menu", onBack: { dismiss() })
            Divider()
            if let note = game.dayChangeNote(now: now) {
                Text(note)
                    .font(Theme.captionFont)
                    .foregroundStyle(.secondary)
                    .multilineTextAlignment(.center)
                    .frame(maxWidth: .infinity)
                    .padding(.vertical, 8)
                    .padding(.horizontal, Theme.cardPadding)
                    .background(Theme.cardBackground)
                    .accessibilityIdentifier("day-change-note")
                Divider()
            }
            chainSection
            Divider()
            if isTimeAttack {
                TimeAttackBar(game: game)
                // Mounted through each solve, so the keyboard stays up.
                WordInputView(game: game)
            } else if !game.isComplete {
                WordInputView(game: game)
            }
        }
    }

    // MARK: - Chain

    private var chainSection: some View {
        Group {
            if let puzzle = game.currentPuzzle {
                ChainView(chain: game.chain, target: puzzle.target)
            }
        }
        .frame(maxWidth: .infinity, maxHeight: .infinity)
        .background(Theme.secondaryBackground)
        .overlay {
            if isTimeAttack && game.isComplete && game.timeAttackSummary == nil {
                solvedBadge
                    .transition(reduceMotion ? .opacity : .scale.combined(with: .opacity))
            }
        }
        .animation(reduceMotion ? nil : Theme.springAnimation, value: game.isComplete)
    }

    // MARK: - Time Attack

    private var solvedBadge: some View {
        Text("Solved! +\(game.score)")
            .font(.system(size: 22, weight: .bold, design: .rounded))
            .foregroundStyle(Theme.chainStart)
            .padding(.horizontal, 20)
            .padding(.vertical, 10)
            .background(Capsule().fill(Theme.cardBackground))
            .accessibilityHidden(true)
    }

    private func celebrateSolve() {
        #if os(iOS)
        AccessibilityNotification.Announcement("Solved, plus \(game.score) points").post()
        #endif
    }
}

/// Time left, puzzles solved and points, just above the input. Fixed height
/// and monospaced digits, so a ticking clock never moves the input row.
struct TimeAttackBar: View {
    let game: GameState

    var body: some View {
        HStack(spacing: 0) {
            item(icon: "timer", value: "\(game.timeAttackSeconds)s", color: timerColor)
            item(icon: "checkmark.circle", value: "\(game.timeAttack?.solved ?? 0)", color: .primary)
            item(icon: "flame", value: "\(game.timeAttack?.score ?? 0)", color: .primary)
        }
        .frame(height: 36)
        .background(Theme.cardBackground)
        .accessibilityElement(children: .ignore)
        .accessibilityLabel(spoken)
        .accessibilityAddTraits(.updatesFrequently)
        .accessibilityIdentifier("time-attack-bar")
    }

    private var spoken: String {
        let solved = game.timeAttack?.solved ?? 0
        return "\(game.timeAttackSeconds) seconds left, \(solved) solved, \(game.timeAttack?.score ?? 0) points"
    }

    private func item(icon: String, value: String, color: Color) -> some View {
        HStack(spacing: 6) {
            Image(systemName: icon)
                .font(.system(size: 15, weight: .semibold))
            Text(value)
                .font(.system(size: 18, weight: .bold, design: .rounded))
                .monospacedDigit()
                .lineLimit(1)
        }
        .foregroundStyle(color)
        .frame(maxWidth: .infinity)
    }

    private var timerColor: Color {
        if game.timeAttackSeconds <= 10 { return Theme.errorRed }
        if game.timeAttackSeconds <= 30 { return Theme.warningOrange }
        return Theme.accent
    }
}
