#if canImport(UIKit)
import UIKit

/// Part of a view as a picture drawn now, unlike a snapshot view, which draws
/// later and shows whatever is there by then. Where the screen's copy can't
/// be had, the layers are drawn instead.
@MainActor
public func stillPicture(of rect: CGRect, in view: UIView) -> UIImage {
    UIGraphicsImageRenderer(bounds: rect).image { context in
        if !view.drawHierarchy(in: view.bounds, afterScreenUpdates: false) {
            view.layer.render(in: context.cgContext)
        }
    }
}
#endif
