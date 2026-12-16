import Foundation

/// Covers already on screen, by URL and side, for a new view to start with.
/// A side not drawn yet starts with the largest drawn of that cover, scaled,
/// while its own loads: a podcast page opened from the grid shows the grid's
/// cover, not a placeholder. Both lists share the images and drop them under
/// memory pressure or past `budget`.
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

    private let exact = NSCache<NSString, Image>()
    private let largest = NSCache<NSString, Sized>()

    public init(budget: Int = .max) {
        exact.totalCostLimit = budget
        largest.totalCostLimit = budget
    }

    public func image(_ url: URL, side: Int) -> (image: Image, exact: Bool)? {
        if let image = exact.object(forKey: Self.key(url, side)) { return (image, true) }
        return largest.object(forKey: url.absoluteString as NSString).map { ($0.image, false) }
    }

    public func keep(_ image: Image, _ url: URL, side: Int, cost: Int) {
        exact.setObject(image, forKey: Self.key(url, side), cost: cost)
        let key = url.absoluteString as NSString
        if side >= largest.object(forKey: key)?.side ?? 0 {
            largest.setObject(Sized(image, side: side), forKey: key, cost: cost)
        }
    }

    private static func key(_ url: URL, _ side: Int) -> NSString {
        "\(side) \(url.absoluteString)" as NSString
    }
}
