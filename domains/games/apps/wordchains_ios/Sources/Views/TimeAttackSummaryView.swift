import SwiftUI

/// The one screen a Time Attack sprint ends on.
struct TimeAttackSummaryView: View {
    let summary: TimeAttackSummary
    let difficulty: Difficulty
    /// The sprint's solved chains, in order.
    let chains: [[String]]
    let onReplay: () -> Void
    let onMenu: () -> Void

    @Environment(\.gameFeedback) private var feedback
    @State private var animateIn = false

    var body: some View {
        ScrollView {
            VStack(spacing: Theme.sectionSpacing) {
                VStack(spacing: 8) {
                    Image(systemName: summary.isNewBest ? "trophy.fill" : "timer")
                        .font(.system(size: 56))
                        .foregroundStyle(summary.isNewBest ? Theme.warningOrange : Theme.accent)
                        .accessibilityHidden(true)
                    Text("Time's up")
                        .font(Theme.titleFont)
                        .multilineTextAlignment(.center)
                        .accessibilityAddTraits(.isHeader)
                    Text("\(difficulty.label) · \(TimeAttack.seconds(TimeAttack.length(for: difficulty))) seconds")
                        .font(Theme.bodyFont)
                        .foregroundStyle(.secondary)
                }

                VStack(spacing: 16) {
                    HStack(spacing: 0) {
                        stat(value: "\(summary.solved)", label: "Solved")
                        Divider().frame(height: 44)
                        stat(value: "\(summary.score)", label: "Points")
                        Divider().frame(height: 44)
                        stat(value: "\(summary.best)", label: "Best")
                    }
                    if summary.isNewBest {
                        Text("New personal best!")
                            .font(.system(size: 15, weight: .semibold, design: .rounded))
                            .foregroundStyle(Theme.warningOrange)
                            .padding(.horizontal, 16)
                            .padding(.vertical, 8)
                            .background(Capsule().fill(Theme.warningOrange.opacity(0.12)))
                    }
                }
                .cardStyle()
                .accessibilityElement(children: .combine)
                .accessibilityIdentifier("time-attack-summary")

                VStack(spacing: 12) {
                    Button(action: onReplay) {
                        Label("Beat your best", systemImage: "arrow.clockwise")
                    }
                    .buttonStyle(PrimaryActionStyle())
                    .accessibilityIdentifier("time-attack-replay")

                    Button("Back to Menu", action: onMenu)
                        .buttonStyle(.bordered)
                        .controlSize(.large)
                }

                if !chains.isEmpty { chainList }
            }
            .frame(maxWidth: .infinity)
            .padding(Theme.cardPadding)
        }
        .background(Theme.secondaryBackground.ignoresSafeArea())
        .definesChainWords()
        .opacity(animateIn ? 1 : 0)
        .scaleEffect(animateIn || feedback.reduceMotion ? 1 : 0.95)
        .onAppear {
            withAnimation(feedback.reduceMotion ? nil : Theme.springAnimation) { animateIn = true }
            #if os(iOS)
            AccessibilityNotification.Announcement(spoken).post()
            #endif
            #if canImport(UIKit)
            feedback.performHaptic {
                UINotificationFeedbackGenerator().notificationOccurred(summary.isNewBest ? .success : .warning)
            }
            #endif
        }
    }

    private var spoken: String {
        "Time's up. \(summary.solved) solved, \(summary.score) points"
            + (summary.isNewBest ? ". New personal best." : ", best \(summary.best).")
    }

    private var chainList: some View {
        VStack(alignment: .leading, spacing: 8) {
            Text("Your Chains")
                .font(Theme.captionFont)
                .foregroundStyle(.secondary)
                .textCase(.uppercase)
                .tracking(1)
            ForEach(Array(chains.enumerated()), id: \.offset) { _, chain in
                Text(DefinitionLink.chain(chain))
                    .font(.system(size: 15, weight: .medium, design: .monospaced))
            }
        }
        .frame(maxWidth: .infinity, alignment: .leading)
        .cardStyle()
    }

    private func stat(value: String, label: String) -> some View {
        VStack(spacing: 6) {
            Text(value)
                .font(.system(size: 28, weight: .bold, design: .rounded))
                .monospacedDigit()
            Text(label)
                .font(Theme.captionFont)
                .foregroundStyle(.secondary)
        }
        .frame(maxWidth: .infinity)
    }
}
