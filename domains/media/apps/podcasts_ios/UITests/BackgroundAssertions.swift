import XCTest

extension XCTestCase {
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
