import SwiftUI

struct PuzzleHeader: View {
    let start: String?
    let target: String?
    let difficulty: Difficulty?
    let mode: String
    let steps: Int

    var body: some View {
        HStack {
            VStack(alignment: .leading, spacing: 4) {
                HStack(spacing: 6) {
                    if let difficulty {
                        Text(difficulty.label)
                            .font(Theme.captionFont)
                            .foregroundStyle(difficulty.color)
                            .padding(.horizontal, 10)
                            .padding(.vertical, 4)
                            .background(Capsule().fill(difficulty.color.opacity(0.12)))
                    }

                    Text(mode)
                        .font(Theme.captionFont)
                        .foregroundStyle(.secondary)
                }

                if let start, let target {
                    HStack(spacing: 8) {
                        Text(start.uppercased())
                            .font(.system(size: 18, weight: .bold, design: .monospaced))
                            .foregroundStyle(Theme.chainStart)
                            .accessibilityIdentifier("puzzle-start")

                        Image(systemName: "arrow.right")
                            .font(.system(size: 14, weight: .bold))
                            .foregroundStyle(.secondary)

                        Text(target.uppercased())
                            .font(.system(size: 18, weight: .bold, design: .monospaced))
                            .foregroundStyle(Theme.chainEnd)
                            .accessibilityIdentifier("puzzle-target")
                    }
                }
            }

            Spacer()

            VStack(alignment: .trailing, spacing: 4) {
                Text("Steps")
                    .font(Theme.captionFont)
                    .foregroundStyle(.secondary)
                Text("\(steps)")
                    .font(.system(size: 24, weight: .bold, design: .rounded))
                    .foregroundStyle(Theme.accent)
            }
        }
        .padding(.horizontal, Theme.cardPadding)
        .padding(.vertical, 14)
        .background(Theme.cardBackground)
    }
}
