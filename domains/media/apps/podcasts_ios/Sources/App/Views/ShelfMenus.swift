import PodcastKit
import SwiftUI
import UIKit

/// The shelf grid's long-press menus and drag to reorder, owned by UIKit. SwiftUI gives a scroll
/// view's `.contextMenu`s one shared interaction and pushes each redraw into
/// the menu that is open, which scrolls it back to its top; this builds each
/// menu once, at the press, from the tile under the finger.
///
/// A menu's actions go through `later`, which holds them until the menu has
/// animated shut: the closing menu flies a picture of the tile back to where
/// it was, and a tile that has already moved would leave that picture behind.
///
/// Moving a lifted tile drags it instead: the menu goes, and each tile it is
/// held over gives up its place, through `move`, so the grid reorders under
/// the finger. A press that doesn't move still opens the menu.
struct ShelfMenus: UIViewRepresentable {
    typealias Later = (@escaping () -> Void) -> Void

    /// Each tile's frame, in `space`.
    let frames: [String: CGRect]
    let menu: (String, @escaping Later) -> UIMenu?
    /// The first tile takes the second's place.
    let move: (String, String) -> Void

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
        context.coordinator.move = move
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

    @MainActor final class Coordinator: NSObject, UIContextMenuInteractionDelegate,
        UIDragInteractionDelegate, UIDropInteractionDelegate {
        var frames: [String: CGRect] = [:]
        var menu: (String, @escaping Later) -> UIMenu? = { _, _ in nil }
        var move: (String, String) -> Void = { _, _ in }
        private let hold = Hold()
        private weak var anchor: UIView?
        private weak var scrollView: UIScrollView?
        private lazy var interaction = UIContextMenuInteraction(delegate: self)
        private lazy var drag = {
            let drag = UIDragInteraction(delegate: self)
            // Off by default on iPhone.
            drag.isEnabled = true
            return drag
        }()
        private lazy var drop = UIDropInteraction(delegate: self)
        /// The tile being dragged, and the last it was held over: a held
        /// finger reports many times, a move is made once per tile.
        private var dragging: String?
        private var heldOver: String?

        func attach(to anchor: UIView) {
            self.anchor = anchor
            var view = anchor.superview
            while let next = view, !(next is UIScrollView) { view = next.superview }
            guard let found = view as? UIScrollView, found !== scrollView else { return }
            detach()
            for added in [interaction, drag, drop] as [any UIInteraction] { found.addInteraction(added) }
            scrollView = found
        }

        /// A menu taken down with its interaction may never say it ended.
        func detach() {
            for added in [interaction, drag, drop] as [any UIInteraction] { scrollView?.removeInteraction(added) }
            scrollView = nil
            dragging = nil
            hold.release()
        }

        func contextMenuInteraction(_ interaction: UIContextMenuInteraction,
                                    configurationForMenuAtLocation location: CGPoint) -> UIContextMenuConfiguration? {
            guard let anchor else { return nil }
            guard let id = tile(at: interaction.location(in: anchor)),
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

        private func tile(at point: CGPoint) -> String? {
            frames.first(where: { $0.value.contains(point) })?.key
        }

        private func preview(of configuration: UIContextMenuConfiguration) -> UITargetedPreview? {
            (configuration.identifier as? String).flatMap { lifted($0, UIPreviewParameters()) }.map {
                UITargetedPreview(view: $0.view, parameters: $0.parameters, target: $0.target)
            }
        }

        /// A picture of the pressed tile, lifted from where it sits.
        private func lifted<Parameters: UIPreviewParameters>(_ id: String, _ parameters: Parameters)
            -> (view: UIView, parameters: Parameters, target: UIPreviewTarget)? {
            guard let anchor, let scrollView, let frame = frames[id] else { return nil }
            let rect = anchor.convert(frame, to: scrollView)
            guard let snapshot = scrollView.resizableSnapshotView(from: rect, afterScreenUpdates: false,
                                                                   withCapInsets: .zero) else { return nil }
            parameters.visiblePath = UIBezierPath(roundedRect: snapshot.bounds, cornerRadius: 12)
            parameters.backgroundColor = .clear
            return (snapshot, parameters, UIPreviewTarget(container: scrollView, center: CGPoint(x: rect.midX, y: rect.midY)))
        }

        func dragInteraction(_ interaction: UIDragInteraction, itemsForBeginning session: any UIDragSession) -> [UIDragItem] {
            guard let anchor, let id = tile(at: session.location(in: anchor)) else { return [] }
            let item = UIDragItem(itemProvider: NSItemProvider())
            item.localObject = id
            dragging = id
            heldOver = id
            return [item]
        }

        func dragInteraction(_ interaction: UIDragInteraction, previewForLifting item: UIDragItem,
                             session: any UIDragSession) -> UITargetedDragPreview? {
            (item.localObject as? String).flatMap { lifted($0, UIDragPreviewParameters()) }.map {
                UITargetedDragPreview(view: $0.view, parameters: $0.parameters, target: $0.target)
            }
        }

        func dragInteraction(_ interaction: UIDragInteraction, sessionIsRestrictedToDraggingApplication session: any UIDragSession) -> Bool {
            true
        }

        func dragInteraction(_ interaction: UIDragInteraction, session: any UIDragSession, didEndWith operation: UIDropOperation) {
            dragging = nil
        }

        func dropInteraction(_ interaction: UIDropInteraction, canHandle session: any UIDropSession) -> Bool {
            session.localDragSession != nil && dragging != nil
        }

        /// Moves go through the hold too: a drag that starts from an open
        /// menu lands while that menu animates shut.
        func dropInteraction(_ interaction: UIDropInteraction, sessionDidUpdate session: any UIDropSession) -> UIDropProposal {
            guard let anchor, let dragging else { return UIDropProposal(operation: .cancel) }
            if let target = tile(at: session.location(in: anchor)), target != heldOver {
                heldOver = target
                if target != dragging { hold.run { [move] in move(dragging, target) } }
            }
            return UIDropProposal(operation: .move)
        }

        /// The grid already moved under the finger; the drop is where it ends.
        func dropInteraction(_ interaction: UIDropInteraction, performDrop session: any UIDropSession) {}
    }
}
