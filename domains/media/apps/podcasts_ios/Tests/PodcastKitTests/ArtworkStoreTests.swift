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

    /// Reading doesn't renew a cover: a feed can swap the art behind a URL.
    func testPastTheBudgetTheOldestStoredGo() {
        let store = store(budget: 25)
        let (a, b, c) = (URL(string: "https://x/a")!, URL(string: "https://x/b")!, URL(string: "https://x/c")!)
        store.store(Data(count: 10), a, pixels: 390)
        clock.tick()
        store.store(Data(count: 10), b, pixels: 390)
        clock.tick()
        _ = store.data(a, pixels: 390)
        clock.tick()
        store.store(Data(count: 10), c, pixels: 390)
        XCTAssertNil(store.data(a, pixels: 390))
        XCTAssertNotNil(store.data(b, pixels: 390))
        XCTAssertNotNil(store.data(c, pixels: 390))
    }

    func testACoverOlderThanAMonthIsFetchedAgain() async {
        let store = store()
        store.store(Data("old".utf8), art, pixels: 390)
        clock.advance(days: 29)
        XCTAssertEqual(store.data(art, pixels: 390), Data("old".utf8))
        clock.advance(days: 2)
        let image = await store.image(art, pixels: 390, decode: decode, fetch: { ("new", Data("new".utf8)) })
        XCTAssertEqual(image, "new")
        XCTAssertEqual(store.data(art, pixels: 390), Data("new".utf8), "and kept again")
    }

    /// Offline, an old cover beats a blank tile.
    func testACoverOlderThanAMonthIsShownWhenTheFetchFails() async {
        let store = store()
        store.store(Data("old".utf8), art, pixels: 390)
        clock.advance(days: 31)
        let image = await store.image(art, pixels: 390, decode: decode, fetch: { nil })
        XCTAssertEqual(image, "old")
    }

    func testACoverOnDiskSkipsTheNetwork() async {
        let store = store()
        store.store(Data("disk".utf8), art, pixels: 390)
        let image = await store.image(art, pixels: 390, decode: decode, fetch: {
            XCTFail("fetched")
            return nil
        })
        XCTAssertEqual(image, "disk")
    }

    func testAFetchedCoverIsKept() async {
        let store = store()
        let image = await store.image(art, pixels: 390, decode: decode, fetch: { ("net", Data("net".utf8)) })
        XCTAssertEqual(image, "net")
        XCTAssertEqual(store.data(art, pixels: 390), Data("net".utf8))
    }

    func testAFileThatWontDecodeIsFetchedAgain() async {
        let store = store()
        store.store(Data("garbage".utf8), art, pixels: 390)
        let image = await store.image(art, pixels: 390, decode: decode, fetch: { ("net", Data("net".utf8)) })
        XCTAssertEqual(image, "net")
        XCTAssertEqual(store.data(art, pixels: 390), Data("net".utf8))
    }

    /// An image that couldn't be encoded is still shown, just not kept.
    func testACoverWithoutBytesIsShownButNotKept() async {
        let store = store()
        let image = await store.image(art, pixels: 390, decode: decode, fetch: { ("net", nil) })
        XCTAssertEqual(image, "net")
        XCTAssertNil(store.data(art, pixels: 390))
    }

    /// Demo covers are data: URLs; they cost nothing to load.
    func testOnlyWebCoversAreKept() async {
        let store = store()
        let inline = URL(string: "data:image/png;base64,AAAA")!
        _ = await store.image(inline, pixels: 390, decode: decode, fetch: { ("inline", Data("inline".utf8)) })
        XCTAssertNil(store.data(inline, pixels: 390))
    }

    /// The app's loads run concurrently, and pruning runs throughout.
    func testConcurrentStoresAndReadsNeverReturnAnotherCoversBytes() {
        let store = store(budget: 200)
        let urls = (0..<20).map { URL(string: "https://x/\($0)")! }
        let wrong = Counter()
        DispatchQueue.concurrentPerform(iterations: 400) { i in
            let n = i % urls.count
            let bytes = Data(repeating: UInt8(n), count: 30)
            store.store(bytes, urls[n], pixels: 390)
            if let read = store.data(urls[(n + 7) % urls.count], pixels: 390),
               read != Data(repeating: UInt8((n + 7) % urls.count), count: 30) {
                wrong.increment()
            }
        }
        XCTAssertEqual(wrong.value, 0)
    }

    private let decode: (Data) async -> String? = { data in
        let text = String(decoding: data, as: UTF8.self)
        return text == "garbage" ? nil : text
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
    func advance(days: Double) { now += days * 86_400 }
}

private final class Counter: @unchecked Sendable {
    private let lock = NSLock()
    private var count = 0
    var value: Int { lock.withLock { count } }
    func increment() { lock.withLock { count += 1 } }
}
