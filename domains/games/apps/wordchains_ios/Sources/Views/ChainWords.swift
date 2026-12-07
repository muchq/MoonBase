import SwiftUI
#if os(iOS)
import UIKit
#endif

/// A finished chain that wraps across rows. Each word is a 44pt button that
/// opens its dictionary entry; Done comes back.
struct ChainWords: View {
    let words: [String]
    var font: Font = .system(.subheadline, design: .monospaced).weight(.medium)

    var body: some View {
        FlowLayout {
            ForEach(Array(ChainLinks.of(words).enumerated()), id: \.offset) { _, link in
                let word = link.word
                HStack(spacing: 2) {
                    Button {
                        #if os(iOS)
                        WordDefinition.show(word)
                        #endif
                    } label: {
                        Text(word)
                            .frame(minWidth: 44, minHeight: 44)
                            .contentShape(Rectangle())
                    }
                    .buttonStyle(.borderless)
                    .accessibilityIdentifier("define-\(word.lowercased())")
                    .accessibilityHint("Shows its definition")
                    if link.arrow {
                        Text("→").foregroundStyle(.secondary).accessibilityHidden(true)
                    }
                }
            }
        }
        .font(font)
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

#if os(iOS)
/// The system dictionary, presented by UIKit rather than a SwiftUI sheet: it
/// dismisses itself on Done, which would leave a sheet's binding stale.
@MainActor
enum WordDefinition {
    static func show(_ word: String) {
        top?.present(UIReferenceLibraryViewController(term: word.lowercased()), animated: true)
    }

    /// Puts away an open definition, and anything it presented in turn, so
    /// what is behind it can't change unseen.
    static func dismiss() {
        guard let definition = presented.first(where: { $0 is UIReferenceLibraryViewController }) else { return }
        definition.presentingViewController?.dismiss(animated: true)
    }

    private static var top: UIViewController? { presented.last }

    /// The root view controller and each one presented over it, bottom up.
    private static var presented: [UIViewController] {
        let scene = UIApplication.shared.connectedScenes
            .first { $0.activationState == .foregroundActive } as? UIWindowScene
        guard var top = scene?.keyWindow?.rootViewController ?? scene?.windows.first?.rootViewController else { return [] }
        var chain = [top]
        while let next = top.presentedViewController { chain.append(next); top = next }
        return chain
    }
}
#endif
