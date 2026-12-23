import Foundation

/// How hard the background is held back behind the rows.
public struct BackgroundLook: Equatable, Sendable {
    /// White over Light Landscape, black over the other backgrounds.
    /// Even the weakest overlay keeps primary text readable.
    public static let dims: ClosedRange<Double> = 0.55...0.85
    /// Blur radius in points, for photos.
    public static let blurs: ClosedRange<Double> = 0...24

    /// WCAG contrast of white text over a white photo under `dim` black,
    /// composited in sRGB as SwiftUI draws it.
    public static func textContrastOnWhite(dim: Double) -> Double {
        1.05 / (luminance(1 - dim) + 0.05)
    }

    /// Worst case for black text on Light Landscape, even over a black ridge.
    public static func textContrastOnBlack(fade: Double) -> Double {
        (luminance(fade) + 0.05) / 0.05
    }

    private static func luminance(_ c: Double) -> Double {
        c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4)
    }

    public let dim: Double
    public let blur: Double

    public init(dim: Double = 0.55, blur: Double = 0) {
        self.dim = dim.clamped(to: Self.dims)
        self.blur = blur.clamped(to: Self.blurs)
    }
}

/// Which part of the photo shows: `zoom` past filling the screen, and `x`, `y`
/// from -1 to 1 across the photo's overflow (-1 shows its left or top edge).
public struct PhotoFraming: Equatable, Sendable {
    public static let zooms: ClosedRange<Double> = 1...4

    public let zoom: Double
    public let x: Double
    public let y: Double

    public init(zoom: Double = 1, x: Double = 0, y: Double = 0) {
        self.zoom = zoom.clamped(to: Self.zooms)
        self.x = x.clamped(to: -1...1)
        self.y = y.clamped(to: -1...1)
    }

    public typealias Size = (width: Double, height: Double)

    /// The photo's drawn size and its centre's offset from the screen's centre.
    public func layout(image: Size, in screen: Size) -> (width: Double, height: Double, dx: Double, dy: Double) {
        let scale = max(screen.width / image.width, screen.height / image.height) * zoom
        let (width, height) = (image.width * scale, image.height * scale)
        return (width, height, -x * (width - screen.width) / 2, -y * (height - screen.height) / 2)
    }

    /// Moved with a finger dragged `by` points, stopping where an edge meets the screen's.
    public func dragged(by drag: (dx: Double, dy: Double), image: Size, in screen: Size) -> PhotoFraming {
        let l = layout(image: image, in: screen)
        let (slackX, slackY) = ((l.width - screen.width) / 2, (l.height - screen.height) / 2)
        return PhotoFraming(zoom: zoom,
                            x: slackX > 0 ? x - drag.dx / slackX : x,
                            y: slackY > 0 ? y - drag.dy / slackY : y)
    }

    public func zoomed(by factor: Double) -> PhotoFraming { PhotoFraming(zoom: zoom * factor, x: x, y: y) }
}

extension Library {
    private static let lookKey = "background-look"
    private static let framingKey = "background-photo-framing"

    public func backgroundLook() throws -> BackgroundLook {
        guard let values = try numbers(Self.lookKey, count: 2) else { return BackgroundLook() }
        return BackgroundLook(dim: values[0], blur: values[1])
    }

    public func setBackgroundLook(_ look: BackgroundLook) throws {
        try setSetting(Self.lookKey, to: "\(look.dim),\(look.blur)")
    }

    public func photoFraming() throws -> PhotoFraming {
        guard let values = try numbers(Self.framingKey, count: 3) else { return PhotoFraming() }
        return PhotoFraming(zoom: values[0], x: values[1], y: values[2])
    }

    public func setPhotoFraming(_ framing: PhotoFraming) throws {
        try setSetting(Self.framingKey, to: "\(framing.zoom),\(framing.x),\(framing.y)")
    }

    /// How solid a folder's tile is, from clear to the system fill.
    public static let folderOpacities: ClosedRange<Double> = 0...1

    public func folderOpacity() throws -> Double {
        try setting(Self.folderOpacityKey).flatMap(Double.init) ?? 1
    }

    public func setFolderOpacity(_ value: Double) throws {
        try setSetting(Self.folderOpacityKey, to: "\(value.clamped(to: Self.folderOpacities))")
    }

    private static let folderOpacityKey = "folder_opacity"

    private func numbers(_ key: String, count: Int) throws -> [Double]? {
        let values = try setting(key)?.split(separator: ",").compactMap { Double($0) }
        return values?.count == count ? values : nil
    }
}

extension Double {
    fileprivate func clamped(to range: ClosedRange<Double>) -> Double { min(max(self, range.lowerBound), range.upperBound) }
}
