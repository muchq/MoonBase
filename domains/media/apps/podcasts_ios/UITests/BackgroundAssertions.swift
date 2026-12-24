import XCTest

extension XCTestCase {
    /// Look for the warm sunlit half of the planet in the empty part of a
    /// one-show folder. The old blue-violet sky also passes the tint check.
    func assertVisiblePlanet() throws {
        let image = try XCTUnwrap(XCUIScreen.main.screenshot().image.cgImage)
        let patch = try XCTUnwrap(image.cropping(to: CGRect(
            x: image.width * 45 / 100, y: image.height * 58 / 100,
            width: image.width / 10, height: image.height * 6 / 100)))
        var rgba = [UInt8](repeating: 0, count: 16 * 16 * 4)
        try rgba.withUnsafeMutableBytes { buffer in
            let context = try XCTUnwrap(CGContext(
                data: buffer.baseAddress, width: 16, height: 16, bitsPerComponent: 8, bytesPerRow: 64,
                space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue))
            context.draw(patch, in: CGRect(x: 0, y: 0, width: 16, height: 16))
        }
        let warm = stride(from: 0, to: rgba.count, by: 4).filter { i in
            Int(rgba[i]) - Int(rgba[i + 2]) > 16
        }
        XCTAssertGreaterThan(warm.count, 64, "Missing sunlit side of the ringed planet")
    }

    /// Full-strength text in light mode, not the grey a list header gives its text.
    func assertDarkText(_ text: XCUIElement) throws {
        let image = try XCTUnwrap(text.screenshot().image.cgImage)
        var grey = [UInt8](repeating: 255, count: image.width * image.height)
        try grey.withUnsafeMutableBytes { buffer in
            let context = try XCTUnwrap(CGContext(
                data: buffer.baseAddress, width: image.width, height: image.height, bitsPerComponent: 8,
                bytesPerRow: image.width, space: CGColorSpaceCreateDeviceGray(),
                bitmapInfo: CGImageAlphaInfo.none.rawValue))
            context.draw(image, in: CGRect(x: 0, y: 0, width: image.width, height: image.height))
        }
        XCTAssertLessThan(try XCTUnwrap(grey.min()), 60, "\(text.label) is grey")
    }

    /// Sample the left margin beside the list content. A selected
    /// image can still be completely covered by opaque system list cells.
    func assertVisiblePastel(minimumChannel: UInt8 = 0, maximumChannel: UInt8 = 255) throws {
        let image = try XCTUnwrap(XCUIScreen.main.screenshot().image.cgImage)
        let strip = try XCTUnwrap(image.cropping(to: CGRect(
            x: image.width / 50, y: image.height / 6, width: 1, height: image.height * 2 / 3)))
        var rgba = [UInt8](repeating: 0, count: strip.height * 4)
        try rgba.withUnsafeMutableBytes { buffer in
            let context = try XCTUnwrap(CGContext(
                data: buffer.baseAddress, width: 1, height: strip.height, bitsPerComponent: 8, bytesPerRow: 4,
                space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue))
            context.draw(strip, in: CGRect(x: 0, y: 0, width: 1, height: strip.height))
        }
        for start in [0, strip.height / 2] {
            let tinted = (start..<(start + strip.height / 2)).filter { y in
                let i = y * 4
                let channels = rgba[i..<(i + 3)]
                return channels.min()! >= minimumChannel && channels.max()! <= maximumChannel
                    && channels.max()! - channels.min()! > 4
            }
            XCTAssertGreaterThan(tinted.count, strip.height / 4, "Expected a tinted background in the selected brightness range")
        }
    }
}
