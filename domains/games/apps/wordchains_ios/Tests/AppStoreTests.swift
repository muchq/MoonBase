import XCTest
@testable import WordChains

// About links to the live listing (iTunes lookup for com.muchq.wordchains),
// without a storefront, so the App Store opens the player's own region.
final class AppStoreTests: XCTestCase {
    func testThePageIsWordChainsListingInAnyRegion() {
        XCTAssertEqual(AppStore.page.absoluteString, "https://apps.apple.com/app/id6838864479")
    }
}
