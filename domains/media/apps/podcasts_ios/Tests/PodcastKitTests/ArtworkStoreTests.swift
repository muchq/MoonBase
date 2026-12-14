import Foundation
import PodcastKit
import XCTest

final class ArtworkStoreTests: XCTestCase {
    private var directory: URL!
    private let clock = Clock()
    private let art = URL(string: "https://cdn.example/art.jpg")!

    override func setUp() {
        directory = FileManager.default.temporaryDirectory.appending(path: "art-\(UUID())")
    }

    override func tearDown() {
        try? FileManager.default.removeItem(at: directory)
    }

    private func store(budget: Int = 1 << 20) -> ArtworkStore {
        ArtworkStore(directory: directory, budget: budget, now: { [clock] in clock.now })
    }

    func testAStoredCoverReadsBackAtItsSizeOnly() {
        let store = store()
        store.store(Data("cover".utf8), art, pixels: 390)
        XCTAssertEqual(store.data(art, pixels: 390), Data("cover".utf8))
        XCTAssertNil(store.data(art, pixels: 840))
        XCTAssertNil(store.data(URL(string: "https://cdn.example/other.jpg")!, pixels: 390))
    }

    /// What an app update is: a new process with the same caches directory.
    func testCoversOutliveTheProcess() {
        store().store(Data("cover".utf8), art, pixels: 390)
        XCTAssertEqual(store().data(art, pixels: 390), Data("cover".utf8))
    }

    /// Feed artwork URLs carry long signed query strings.
    func testAURLLongerThanAFileNameIsStored() {
        let long = URL(string: "https://cdn.example/art.jpg?sig=" + String(repeating: "a", count: 600))!
        let store = store()
        store.store(Data("cover".utf8), long, pixels: 390)
        XCTAssertEqual(store.data(long, pixels: 390), Data("cover".utf8))
    }

    func testPastTheBudgetTheLeastRecentlyReadGo() {
        let store = store(budget: 25)
        let (a, b, c) = (URL(string: "https://x/a")!, URL(string: "https://x/b")!, URL(string: "https://x/c")!)
        store.store(Data(count: 10), a, pixels: 390)
        clock.tick()
        store.store(Data(count: 10), b, pixels: 390)
        clock.tick()
        _ = store.data(a, pixels: 390)
        clock.tick()
        store.store(Data(count: 10), c, pixels: 390)
        XCTAssertNotNil(store.data(a, pixels: 390), "read most recently")
        XCTAssertNil(store.data(b, pixels: 390))
        XCTAssertNotNil(store.data(c, pixels: 390), "just stored")
    }

    func testACoverBiggerThanTheBudgetIsNotKept() {
        let store = store(budget: 5)
        store.store(Data(count: 10), art, pixels: 390)
        XCTAssertNil(store.data(art, pixels: 390))
    }
}

private final class Clock: @unchecked Sendable {
    private(set) var now = Date(timeIntervalSince1970: 1_800_000_000)
    func tick() { now += 60 }
}
