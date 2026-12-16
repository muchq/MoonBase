import PodcastKit
import SwiftUI
import UIKit

/// The shelf grid's long-press menus and drag to reorder, owned by UIKit.
/// SwiftUI gives a scroll view's `.contextMenu`s one shared interaction and
/// pushes each redraw into the menu that is open, which scrolls it back to its
/// top; this builds each menu once, at the press, from the tile under the
/// finger.
///
/// A menu's actions go through `later`, which holds them until the menu has
/// animated shut: the closing menu flies a picture of the tile back to where
/// it was, and a tile that has already moved would leave that picture behind.
///
/// Moving a lifted tile drags it instead: the menu goes, and each tile it is
/// held over gives up its place, through `move`, so the grid reorders under
/// the finger; held near the top or bottom, the grid scrolls. Held a moment
/// over a tile it can go into, that tile lights up, and letting go there puts
/// it in, through `file`. A press that doesn't move still opens the menu.
struct ShelfMenus: UIViewRepresentable {
    typealias Later = (@escaping () -> Void) -> Void

    /// Each on-screen tile's frame, in `space`.
    let frames: [String: CGRect]
    let menu: (String, @escaping Later) -> UIMenu?
    /// The first tile takes the second's place.
    let move: (String, String) -> Void
    /// The tile being dragged, for the grid to hide: the finger carries it.
    let lifted: (String?) -> Void
    /// What dropping the first tile on the second does, if it can go in.
    let file: (String, String) -> (() -> Void)?
    /// The tile a drop now would put the dragged one into, for the grid to light up.
    let filing: (String?) -> Void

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
        context.coordinator.lifted = lifted
        context.coordinator.file = file
        context.coordinator.filing = filing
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
        var lifted: (String?) -> Void = { _ in }
        var file: (String, String) -> (() -> Void)? = { _, _ in nil }
        var filing: (String?) -> Void = { _ in }
        /// Where the dropped tile went in, for its picture to fly to.
        private var filedInto: String?
        private let hold = Hold()
        private weak var anchor: UIView?
        private weak var scrollView: UIScrollView?
        private lazy var interaction = UIContextMenuInteraction(delegate: self)
        private lazy var lift = {
            let lift = UIDragInteraction(delegate: self)
            // Off by default on iPhone.
            lift.isEnabled = true
            return lift
        }()
        private lazy var drop = UIDropInteraction(delegate: self)
        private var drag = GridDrag()
        /// Where the finger is, in the scroll view, while it is over it.
        private var finger: CGPoint?
        private var edgeScroll: CADisplayLink?

        func attach(to anchor: UIView) {
            self.anchor = anchor
            var view = anchor.superview
            while let next = view, !(next is UIScrollView) { view = next.superview }
            guard let found = view as? UIScrollView, found !== scrollView else { return }
            detach()
            for added in [interaction, lift, drop] as [any UIInteraction] { found.addInteraction(added) }
            scrollView = found
        }

        /// A menu taken down with its interaction may never say it ended.
        func detach() {
            for added in [interaction, lift, drop] as [any UIInteraction] { scrollView?.removeInteraction(added) }
            scrollView = nil
            endDrag()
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
            (configuration.identifier as? String).flatMap { snapshot($0, UIPreviewParameters()) }.map {
                UITargetedPreview(view: $0.view, parameters: $0.parameters, target: $0.target)
            }
        }

        /// A picture of the pressed tile, lifted from where it sits. A drag's
        /// is `still`: a snapshot view draws later, after the drag has hidden
        /// the tile, and would carry an empty slot.
        private func snapshot<Parameters: UIPreviewParameters>(_ id: String, _ parameters: Parameters, still: Bool = false)
            -> (view: UIView, parameters: Parameters, target: UIPreviewTarget)? {
            guard let anchor, let scrollView, let frame = frames[id] else { return nil }
            let rect = anchor.convert(frame, to: scrollView)
            let snapshot: UIView
            if still {
                snapshot = UIImageView(image: stillPicture(of: rect, in: scrollView))
            } else {
                guard let view = scrollView.resizableSnapshotView(from: rect, afterScreenUpdates: false,
                                                                  withCapInsets: .zero) else { return nil }
                snapshot = view
            }
            parameters.visiblePath = UIBezierPath(roundedRect: snapshot.bounds, cornerRadius: 12)
            parameters.backgroundColor = .clear
            return (snapshot, parameters, UIPreviewTarget(container: scrollView, center: CGPoint(x: rect.midX, y: rect.midY)))
        }

        func dragInteraction(_ interaction: UIDragInteraction, itemsForBeginning session: any UIDragSession) -> [UIDragItem] {
            guard let anchor, let id = tile(at: session.location(in: anchor)) else { return [] }
            let item = UIDragItem(itemProvider: NSItemProvider())
            item.localObject = id
            return [item]
        }

        /// A lift that never moves opens the menu, and no drag begins.
        func dragInteraction(_ interaction: UIDragInteraction, sessionWillBegin session: any UIDragSession) {
            guard let id = session.items.first?.localObject as? String else { return }
            drag.begin(id)
            lifted(id)
            let link = CADisplayLink(target: self, selector: #selector(tick))
            link.add(to: .main, forMode: .common)
            edgeScroll = link
        }

        /// Sent back where the tile sits now: it may have moved since the lift.
        func dragInteraction(_ interaction: UIDragInteraction, previewForCancelling item: UIDragItem,
                             withDefault defaultPreview: UITargetedDragPreview) -> UITargetedDragPreview? {
            settled(item, defaultPreview)
        }

        func dragInteraction(_ interaction: UIDragInteraction, previewForLifting item: UIDragItem,
                             session: any UIDragSession) -> UITargetedDragPreview? {
            (item.localObject as? String).flatMap { snapshot($0, UIDragPreviewParameters(), still: true) }.map {
                UITargetedDragPreview(view: $0.view, parameters: $0.parameters, target: $0.target)
            }
        }

        func dragInteraction(_ interaction: UIDragInteraction, sessionIsRestrictedToDraggingApplication session: any UIDragSession) -> Bool {
            true
        }

        func dragInteraction(_ interaction: UIDragInteraction, session: any UIDragSession, didEndWith operation: UIDropOperation) {
            endDrag()
        }

        private func endDrag() {
            edgeScroll?.invalidate()
            edgeScroll = nil
            finger = nil
            if drag.dragging != nil { lifted(nil) }
            if drag.filing != nil { filing(nil) }
            filedInto = nil
            drag.end()
        }

        func dropInteraction(_ interaction: UIDropInteraction, canHandle session: any UIDropSession) -> Bool {
            session.localDragSession != nil && drag.dragging != nil
        }

        func dropInteraction(_ interaction: UIDropInteraction, sessionDidUpdate session: any UIDropSession) -> UIDropProposal {
            guard drag.dragging != nil, let scrollView else { return UIDropProposal(operation: .cancel) }
            finger = session.location(in: scrollView)
            follow()
            return UIDropProposal(operation: .move)
        }

        func dropInteraction(_ interaction: UIDropInteraction, sessionDidExit session: any UIDropSession) {
            finger = nil
            if drag.hover(nil, into: false, at: CACurrentMediaTime()) { filing(nil) }
        }

        /// The grid already moved under the finger; the drop is where it ends,
        /// unless it is into the lit tile.
        func dropInteraction(_ interaction: UIDropInteraction, performDrop session: any UIDropSession) {
            guard let dragging = drag.dragging, let into = drag.filing, let action = file(dragging, into) else { return }
            filedInto = into
            hold.run(action)
        }

        func dropInteraction(_ interaction: UIDropInteraction, previewForDropping item: UIDragItem,
                             withDefault defaultPreview: UITargetedDragPreview) -> UITargetedDragPreview? {
            settled(item, defaultPreview)
        }

        /// Moves go through the hold too: a drag that starts from an open
        /// menu lands while that menu animates shut.
        private func follow() {
            guard let anchor, let scrollView, let finger, let dragging = drag.dragging else { return }
            let target = tile(at: anchor.convert(finger, from: scrollView))
            let into = target.map { file(dragging, $0) != nil } ?? false
            if drag.hover(target, into: into, at: CACurrentMediaTime()) { filing(drag.filing) }
            guard let next = drag.over(target) else { return }
            hold.run { [move] in move(next.id, next.target) }
        }

        /// Each frame: a finger held still waits out its time over a tile, and
        /// near an edge the grid scrolls, the finger staying put on screen.
        @objc private func tick() {
            guard let scrollView, let point = finger else { return }
            defer { follow() }
            let visible = scrollView.bounds
            let step = EdgeScroll.step(y: point.y, top: visible.minY, bottom: visible.maxY)
            guard step != 0 else { return }
            let insets = scrollView.adjustedContentInset
            let top = -insets.top
            let bottom = max(top, scrollView.contentSize.height + insets.bottom - visible.height)
            let y = min(max(visible.minY + step, top), bottom)
            guard y != visible.minY else { return }
            scrollView.contentOffset.y = y
            finger = CGPoint(x: point.x, y: point.y + y - visible.minY)
        }

        /// To the tile's slot when it is on screen; otherwise it settles under the
        /// finger, since the lift's origin is no longer where the tile is.
        private func settled(_ item: UIDragItem, _ preview: UITargetedDragPreview) -> UITargetedDragPreview? {
            guard let anchor, let scrollView, let id = item.localObject as? String else { return nil }
            if let into = filedInto, let frame = frames[into] {
                let rect = anchor.convert(frame, to: scrollView)
                return preview.retargetedPreview(with: UIDragPreviewTarget(
                    container: scrollView, center: CGPoint(x: rect.midX, y: rect.midY),
                    transform: CGAffineTransform(scaleX: 0.3, y: 0.3)))
            }
            let center = frames[id].map { anchor.convert($0, to: scrollView) }.map { CGPoint(x: $0.midX, y: $0.midY) } ?? finger
            guard let center else { return nil }
            return preview.retargetedPreview(with: UIDragPreviewTarget(container: scrollView, center: center))
        }
    }
}
