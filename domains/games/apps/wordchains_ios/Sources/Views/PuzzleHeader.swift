import SwiftUI

struct PuzzleHeader: View {
    @Environment(\.dynamicTypeSize) private var dynamicTypeSize

    let start: String?
    let target: String?
    let difficulty: Difficulty?
    let mode: String
    let steps: Int
    let backIdentifier: String
    let onBack: () -> Void

    private let backSize: CGFloat = 44
    private let headingSpacing: CGFloat = 10

    var body: some View {
        VStack(alignment: .leading, spacing: 4) {
            HStack(spacing: headingSpacing) {
                backButton
                heading
            }
            puzzleDetails
                .padding(.leading, dynamicTypeSize.isAccessibilitySize ? 0 : backSize + headingSpacing)
        }
        .padding(.horizontal, Theme.cardPadding)
        .padding(.top, 4)
        .padding(.bottom, 10)
        .background(Theme.cardBackground)
    }

    private var backButton: some View {
        Button(action: onBack) {
            Image(systemName: "chevron.backward")
                .font(.system(size: 17, weight: .semibold))
                .foregroundStyle(.primary)
                .frame(width: backSize, height: backSize)
                .background(Theme.secondaryBackground, in: Circle())
                .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .accessibilityLabel("Back to menu")
        .accessibilityIdentifier(backIdentifier)
    }

    @ViewBuilder
    private var heading: some View {
        if let difficulty {
            ViewThatFits(in: .horizontal) {
                HStack(spacing: headingSpacing) {
                    modeLabel
                    Text(difficulty.label)
                        .font(Theme.captionFont)
                        .foregroundStyle(difficulty.color)
                        .padding(.horizontal, 10)
                        .padding(.vertical, 4)
                        .background(difficulty.color.opacity(0.12), in: Capsule())
                        .accessibilityIdentifier("puzzle-difficulty")
                }
                .fixedSize(horizontal: true, vertical: false)

                HStack(spacing: headingSpacing) {
                    modeLabel
                        .fixedSize(horizontal: false, vertical: true)
                    compactDifficulty(difficulty)
                }
            }
        } else {
            modeLabel
        }
    }

    private var modeLabel: some View {
        Text(mode)
            .font(.system(.headline, design: .rounded))
            .accessibilityAddTraits(.isHeader)
            .accessibilityIdentifier("puzzle-mode")
    }

    private func compactDifficulty(_ difficulty: Difficulty) -> some View {
        HStack(alignment: .bottom, spacing: 2) {
            ForEach(0..<3) { index in
                RoundedRectangle(cornerRadius: 1)
                    .fill(index < difficulty.letterCount - 2 ? difficulty.color : difficulty.color.opacity(0.18))
                    .frame(width: 4, height: CGFloat(6 + index * 4))
            }
        }
        .frame(width: 32, height: 26)
        .background(difficulty.color.opacity(0.12), in: Capsule())
        .accessibilityElement(children: .ignore)
        .accessibilityLabel(difficulty.label)
        .accessibilityIdentifier("puzzle-difficulty-compact")
    }

    private var puzzleDetails: some View {
        HStack(alignment: .firstTextBaseline) {
            if let start, let target {
                HStack(spacing: 8) {
                    Text(start.uppercased())
                        .foregroundStyle(Theme.chainStart)
                        .accessibilityIdentifier("puzzle-start")

                    Image(systemName: "arrow.right")
                        .font(.system(size: 14, weight: .bold))
                        .foregroundStyle(.secondary)
                        .accessibilityHidden(true)

                    Text(target.uppercased())
                        .foregroundStyle(Theme.chainEnd)
                        .accessibilityIdentifier("puzzle-target")
                }
                .font(.system(size: 18, weight: .bold, design: .monospaced))
                .fixedSize()
            }

            Spacer(minLength: 8)

            HStack(alignment: .firstTextBaseline, spacing: 4) {
                Text("\(steps)")
                    .font(.system(size: 24, weight: .bold, design: .rounded))
                    .monospacedDigit()
                    .foregroundStyle(Theme.accent)
                Text("Steps")
                    .font(Theme.captionFont)
                    .foregroundStyle(.secondary)
            }
            .accessibilityElement(children: .ignore)
            .accessibilityLabel("\(steps) steps")
        }
    }
}
