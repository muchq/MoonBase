@testable import PodcastKit
import XCTest

/// About links to the live listing without a storefront, so the App Store
/// opens each person's own region.
final class AppStoreTests: XCTestCase {
    func testThePageIsTippyCastsListingInAnyRegion() {
        XCTAssertEqual(AppStore.page.absoluteString, "https://apps.apple.com/app/id6846213549")
    }
}
