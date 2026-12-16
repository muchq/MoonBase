import PodcastKit
import SwiftUI
import UIKit

/// The shelf grid's long-press menus, owned by UIKit. SwiftUI gives a scroll
/// view's `.contextMenu`s one shared interaction and pushes each redraw into
/// the menu that is open, which scrolls it back to its top; this builds each
/// menu once, at the press, from the tile under the finger.
///
/// A menu's actions go through `later`, which holds them until the menu has
/// animated shut: the closing menu flies a picture of the tile back to where
/// it was, and a tile that has already moved would leave that picture behind.
struct ShelfMenus: UIViewRepresentable {
    typealias Later = (@escaping () -> Void) -> Void

    /// Each tile's frame, in `space`.
    let frames: [String: CGRect]
    let menu: (String, @escaping Later) -> UIMenu?

    static let space = "shelf-menus"

    func makeCoordinator() -> Coordinator { Coordinator() }

    func makeUIView(context: Context) -> Anchor {
        let anchor = Anchor()
        anchor.coordinator = context.coordinator
        return anchor
    }

    func updateUIView(_ anchor: Anchor, context: Context) {
        context.coordinator.frames = frames
        context.coordinator.menu = menu
    }

    static func dismantleUIView(_ anchor: Anchor, coordinator: Coordinator) {
        coordinator.detach()
    }

    /// Sits behind the grid, so its bounds are the grid's; the interaction
    /// goes on the scroll view around it.
    final class Anchor: UIView {
        weak var coordinator: Coordinator?

        override func didMoveToWindow() {
            super.didMoveToWindow()
            if window == nil { coordinator?.detach() } else { coordinator?.attach(to: self) }
        }
    }

    @MainActor final class Coordinator: NSObject, UIContextMenuInteractionDelegate {
        var frames: [String: CGRect] = [:]
        var menu: (String, @escaping Later) -> UIMenu? = { _, _ in nil }
        private let hold = Hold()
        private weak var anchor: UIView?
        private weak var scrollView: UIScrollView?
        private lazy var interaction = UIContextMenuInteraction(delegate: self)

        func attach(to anchor: UIView) {
            self.anchor = anchor
            var view = anchor.superview
            while let next = view, !(next is UIScrollView) { view = next.superview }
            guard let found = view as? UIScrollView, found !== scrollView else { return }
            detach()
            found.addInteraction(interaction)
            scrollView = found
        }

        /// A menu taken down with its interaction may never say it ended.
        func detach() {
            scrollView?.removeInteraction(interaction)
            scrollView = nil
            hold.release()
        }

        func contextMenuInteraction(_ interaction: UIContextMenuInteraction,
                                    configurationForMenuAtLocation location: CGPoint) -> UIContextMenuConfiguration? {
            guard let anchor else { return nil }
            let point = interaction.location(in: anchor)
            guard let id = frames.first(where: { $0.value.contains(point) })?.key,
                  let menu = menu(id, { [hold] in hold.run($0) }) else { return nil }
            return UIContextMenuConfiguration(identifier: id as NSString, previewProvider: nil) { _ in menu }
        }

        func contextMenuInteraction(_ interaction: UIContextMenuInteraction,
                                    willDisplayMenuFor configuration: UIContextMenuConfiguration,
                                    animator: (any UIContextMenuInteractionAnimating)?) {
            hold.begin()
        }

        func contextMenuInteraction(_ interaction: UIContextMenuInteraction,
                                    willEndFor configuration: UIContextMenuConfiguration,
                                    animator: (any UIContextMenuInteractionAnimating)?) {
            guard let animator else { return hold.end() }
            animator.addCompletion { [hold] in hold.end() }
        }

        func contextMenuInteraction(_ interaction: UIContextMenuInteraction, configuration: UIContextMenuConfiguration,
                                    highlightPreviewForItemWithIdentifier identifier: any NSCopying) -> UITargetedPreview? {
            preview(of: configuration)
        }

        func contextMenuInteraction(_ interaction: UIContextMenuInteraction, configuration: UIContextMenuConfiguration,
                                    dismissalPreviewForItemWithIdentifier identifier: any NSCopying) -> UITargetedPreview? {
            preview(of: configuration)
        }

        /// A picture of the pressed tile, lifted from where it sits.
        private func preview(of configuration: UIContextMenuConfiguration) -> UITargetedPreview? {
            guard let anchor, let scrollView, let id = configuration.identifier as? String,
                  let frame = frames[id] else { return nil }
            let rect = anchor.convert(frame, to: scrollView)
            guard let snapshot = scrollView.resizableSnapshotView(from: rect, afterScreenUpdates: false,
                                                                   withCapInsets: .zero) else { return nil }
            let parameters = UIPreviewParameters()
            parameters.visiblePath = UIBezierPath(roundedRect: snapshot.bounds, cornerRadius: 12)
            parameters.backgroundColor = .clear
            return UITargetedPreview(view: snapshot, parameters: parameters,
                                     target: UIPreviewTarget(container: scrollView, center: CGPoint(x: rect.midX, y: rect.midY)))
        }
    }
}
