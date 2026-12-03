import SwiftUI

struct ContentView: View {
    @State private var game = GameState(sprintHints: ProcessInfo.processInfo.arguments.contains("-sprintHints"))
    @State private var invitation: RaceInvitation?
    private var feedbackSettings = GameFeedbackSettings()
    @Environment(\.accessibilityReduceMotion) private var systemReduceMotion

    var body: some View {
        let feedback = feedbackSettings.feedback(systemReduceMotion: systemReduceMotion)

        Group {
            if game.isLoading {
                loadingView
            } else if game.graph == nil {
                errorView
            } else {
                MenuView(
                    game: game,
                    invitation: $invitation,
                    settings: SettingsView(
                        soundEffectsEnabled: feedbackSettings.$soundEffectsEnabled,
                        hapticsEnabled: feedbackSettings.$hapticsEnabled,
                        prefersReducedMotion: feedbackSettings.$prefersReducedMotion
                    )
                )
            }
        }
        .environment(\.gameFeedback, feedback)
        #if os(iOS)
        .onChange(of: feedback.soundEffectsEnabled) { _, _ in
            feedback.stopSoundIfDisabled { GameSoundPlayer.shared.stop() }
        }
        #endif
        .tint(Theme.accent)
        .onOpenURL(perform: acceptInvitation)
        .onAppear {
            game.loadGraph()
            #if targetEnvironment(simulator)
            if ProcessInfo.processInfo.arguments.contains("-raceRoomUITest"),
               let link = ProcessInfo.processInfo.environment["WORDCHAINS_TEST_INVITE_URL"],
               let url = URL(string: link) {
                acceptInvitation(url)
            }
            #endif
        }
    }

    private func acceptInvitation(_ url: URL) {
        if let invite = RaceInvitation(url: url) { invitation = invite }
    }

    private var loadingView: some View {
        LoadingFractal()
            .frame(width: 52, height: 52)
            .accessibilityHidden(true)
            .frame(maxWidth: .infinity, maxHeight: .infinity)
            .background(Theme.secondaryBackground.ignoresSafeArea())
    }

    private var errorView: some View {
        VStack(spacing: 16) {
            Image(systemName: "exclamationmark.triangle")
                .font(.system(size: 48))
                .foregroundStyle(Theme.warningOrange)

            Text("Could not load word graph")
                .font(Theme.headlineFont)

            Text("Make sure word_graph.json is bundled with the app.")
                .font(Theme.bodyFont)
                .foregroundStyle(.secondary)
                .multilineTextAlignment(.center)

            Button("Retry") {
                game.loadGraph()
            }
            .font(Theme.bodyFont)
            .foregroundStyle(Theme.accent)
        }
        .padding(Theme.cardPadding)
        .frame(maxWidth: .infinity, maxHeight: .infinity)
        .background(Theme.secondaryBackground.ignoresSafeArea())
    }
}

private struct LoadingFractal: View {
    @Environment(\.gameFeedback.reduceMotion) private var reduceMotion

    var body: some View {
        TimelineView(.animation(minimumInterval: 1.0 / 30, paused: reduceMotion)) { timeline in
            // Ease between a shallow outline and a deeper snowflake every six seconds.
            let phase = timeline.date.timeIntervalSinceReferenceDate * (2 * Double.pi / 6)
            let depth = reduceMotion ? 0.65 : 0.65 + 0.35 * sin(phase)

            Canvas { context, size in
                let center = CGPoint(x: size.width / 2, y: size.height / 2)
                let radius = min(size.width, size.height) * 0.43
                let sideOffset = radius * sqrt(3.0) / 2
                let top = CGPoint(x: center.x, y: center.y - radius)
                let right = CGPoint(x: center.x + sideOffset, y: center.y + radius / 2)
                let left = CGPoint(x: center.x - sideOffset, y: right.y)

                var path = Path()
                path.move(to: top)
                for (start, end) in [(top, right), (right, left), (left, top)] {
                    appendEdge(from: start, to: end, depth: CGFloat(depth), levels: 2, to: &path)
                }
                path.closeSubpath()
                context.stroke(path, with: .color(Theme.accent), style: StrokeStyle(lineWidth: 1.5, lineJoin: .round))
            }
        }
    }

    // Replace each edge with four smaller edges, using the same bend at each level.
    private func appendEdge(from start: CGPoint, to end: CGPoint, depth: CGFloat, levels: Int, to path: inout Path) {
        guard levels > 0 else {
            path.addLine(to: end)
            return
        }

        let dx = end.x - start.x
        let dy = end.y - start.y
        let first = CGPoint(x: start.x + dx / 3, y: start.y + dy / 3)
        let last = CGPoint(x: end.x - dx / 3, y: end.y - dy / 3)
        let height = depth * sqrt(3.0) / 6
        let peak = CGPoint(x: start.x + dx / 2 + dy * height, y: start.y + dy / 2 - dx * height)

        for (a, b) in [(start, first), (first, peak), (peak, last), (last, end)] {
            appendEdge(from: a, to: b, depth: depth, levels: levels - 1, to: &path)
        }
    }
}
