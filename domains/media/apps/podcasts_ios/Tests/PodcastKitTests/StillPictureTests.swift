#if canImport(UIKit)
@testable import PodcastKit
import UIKit
import XCTest

/// #1890: a dragged tile hides once the drag begins, so its picture must
/// already hold it.
@MainActor
final class StillPictureTests: XCTestCase {
    func testThePictureStillShowsATileHiddenAfterItWasTaken() throws {
        let scroll = UIScrollView(frame: CGRect(x: 0, y: 0, width: 300, height: 300))
        scroll.contentSize = CGSize(width: 300, height: 1000)
        let tile = UIView(frame: CGRect(x: 100, y: 500, width: 100, height: 100))
        tile.backgroundColor = .red
        scroll.addSubview(tile)
        scroll.contentOffset = CGPoint(x: 0, y: 400)

        let picture = stillPicture(of: tile.frame, in: scroll)
        tile.alpha = 0

        XCTAssertEqual(picture.size, tile.frame.size)
        let middle = try XCTUnwrap(pixel(of: picture, at: CGPoint(x: 0.5, y: 0.5)))
        XCTAssertGreaterThan(middle.red, 200)
        XCTAssertLessThan(middle.green, 50)
        XCTAssertGreaterThan(middle.alpha, 200)
    }

    private func pixel(of image: UIImage, at unit: CGPoint) -> (red: UInt8, green: UInt8, alpha: UInt8)? {
        guard let cg = image.cgImage else { return nil }
        var bytes = [UInt8](repeating: 0, count: 4)
        let drawn = bytes.withUnsafeMutableBytes { buffer -> Bool in
            guard let context = CGContext(data: buffer.baseAddress, width: 1, height: 1, bitsPerComponent: 8, bytesPerRow: 4,
                                          space: CGColorSpaceCreateDeviceRGB(),
                                          bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue) else { return false }
            let x = CGFloat(cg.width) * unit.x, y = CGFloat(cg.height) * unit.y
            context.draw(cg, in: CGRect(x: -x, y: -y, width: CGFloat(cg.width), height: CGFloat(cg.height)))
            return true
        }
        return drawn ? (bytes[0], bytes[1], bytes[3]) : nil
    }
}
#endif
