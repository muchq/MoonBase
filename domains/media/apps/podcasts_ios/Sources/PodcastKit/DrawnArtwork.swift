import Foundation

/// The largest copy of each cover drawn so far, for a new view to start with.
/// It is enough for any side up to its own. A larger side starts with it,
/// scaled, while its own copy loads: a podcast page opened from the grid shows
/// the grid's cover, not a placeholder. Past twice its side a stand-in is a
/// smear, so the placeholder stays. Dropped under memory pressure or past
/// `budget`.
@MainActor
public final class DrawnArtwork<Image: AnyObject> {
    private final class Sized {
        let image: Image
        let side: Int
        init(_ image: Image, side: Int) {
            self.image = image
            self.side = side
        }
    }

    private let drawn = NSCache<NSString, Sized>()

    public init(budget: Int = .max) {
        drawn.totalCostLimit = budget
    }

    public func image(_ url: URL, side: Int) -> (image: Image, enough: Bool)? {
        guard let kept = drawn.object(forKey: url.absoluteString as NSString), kept.side * 2 >= side else { return nil }
        return (kept.image, kept.side >= side)
    }

    public func keep(_ image: Image, _ url: URL, side: Int, cost: Int) {
        let key = url.absoluteString as NSString
        if side >= drawn.object(forKey: key)?.side ?? 0 {
            drawn.setObject(Sized(image, side: side), forKey: key, cost: cost)
        }
    }
}
