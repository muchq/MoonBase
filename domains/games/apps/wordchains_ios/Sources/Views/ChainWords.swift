import SwiftUI

/// A finished chain that wraps across rows. Each word is a 44pt button that
/// shows its definition in a popover.
struct ChainWords: View {
    let words: [String]
    var font: Font = .system(.subheadline, design: .monospaced).weight(.medium)

    var body: some View {
        FlowLayout {
            ForEach(Array(ChainLinks.of(words).enumerated()), id: \.offset) { _, link in
                HStack(spacing: 2) {
                    ChainWord(word: link.word)
                    if link.arrow {
                        Text("→").foregroundStyle(.secondary).accessibilityHidden(true)
                    }
                }
                // Whole words always: a narrower placement than measured
                // (seen with Bold Text and Show Borders) wraps, never truncates.
                .fixedSize()
            }
        }
        .font(font)
        // Decode the bundled definitions off the main thread before a tap needs them.
        .task { await Task.detached(priority: .utility) { _ = Definitions.bundled }.value }
    }
}

private struct ChainWord: View {
    let word: String
    @State private var card: Definitions.Card?

    var body: some View {
        Button {
            var rng = SystemRandomNumberGenerator()
            card = Definitions.card(for: word, in: Definitions.bundled) { Definitions.quip(using: &rng) }
        } label: {
            Text(word)
                .frame(minWidth: 44, minHeight: 44)
                .contentShape(Rectangle())
        }
        .buttonStyle(.borderless)
        .accessibilityIdentifier("define-\(word.lowercased())")
        .accessibilityHint("Shows its definition")
        // The ladders a word sits in are gone once a race starts, and with
        // them any popover anchored there.
        .modifier(DefinitionPopover(card: $card))
    }
}

extension Definitions {
    /// Read when a chain first shows, not at launch.
    static let bundled: [String: Entry] = load(from: .main) ?? [:]
}

extension Definitions.Card: Identifiable {
    var id: String { word }
}

/// Above the word: placed beside one near the screen's edge, the card's text
/// is clipped. The arrow edge is the card's own edge that points at the word.
private struct DefinitionPopover: ViewModifier {
    @Binding var card: Definitions.Card?

    func body(content: Content) -> some View {
        if #available(iOS 18.0, *) {
            content.popover(item: $card, arrowEdge: .bottom) { DefinitionCard(card: $0) }
        } else {
            content.popover(item: $card) { DefinitionCard(card: $0) }
        }
    }
}

private struct DefinitionCard: View {
    let card: Definitions.Card

    var body: some View {
        // At the largest text sizes a long gloss outgrows the screen; it scrolls.
        ViewThatFits(in: .vertical) {
            content
            ScrollView { content }
        }
        // A small popover on iPhone too, not a full sheet.
        .presentationCompactAdaptation(.popover)
    }

    private var content: some View {
        VStack(alignment: .leading, spacing: 4) {
            Text(card.word).font(.headline)
            if let note = card.note {
                Text(note).font(.caption).italic().foregroundStyle(.secondary)
            }
            Text(card.text)
                .font(.subheadline)
                .foregroundStyle(card.known ? .primary : .secondary)
                .fixedSize(horizontal: false, vertical: true)
        }
        .padding()
        .frame(width: 280, alignment: .leading)
        .accessibilityElement(children: .combine)
        .accessibilityIdentifier("word-definition")
    }
}

private struct FlowLayout: Layout {
    func sizeThatFits(proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) -> CGSize {
        frames(subviews, width: proposal.width ?? .infinity).reduce(.zero) {
            CGSize(width: max($0.width, $1.maxX), height: max($0.height, $1.maxY))
        }
    }

    func placeSubviews(in bounds: CGRect, proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) {
        for (subview, frame) in zip(subviews, frames(subviews, width: bounds.width)) {
            subview.place(at: CGPoint(x: bounds.minX + frame.minX, y: bounds.minY + frame.minY),
                          proposal: ProposedViewSize(frame.size))
        }
    }

    private func frames(_ subviews: Subviews, width: CGFloat) -> [CGRect] {
        FlowRows.frames(for: subviews.map { $0.sizeThatFits(.unspecified) }, width: width, spacing: 0)
    }
}
