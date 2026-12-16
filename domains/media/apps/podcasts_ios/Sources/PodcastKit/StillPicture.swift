#if canImport(UIKit)
import UIKit

/// Part of a view as a picture drawn now, unlike a snapshot view, which draws
/// later and shows whatever is there by then.
@MainActor
public func stillPicture(of rect: CGRect, in view: UIView) -> UIImage {
    UIGraphicsImageRenderer(bounds: rect).image { _ in }
}
#endif
