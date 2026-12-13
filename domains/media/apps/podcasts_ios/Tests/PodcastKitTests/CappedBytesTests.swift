import PodcastKit
import XCTest

final class CappedBytesTests: XCTestCase {
    func testABodyWithinTheLimitIsKept() async throws {
        let data = try await CappedBytes.collect(Bytes(count: 10), limit: 10)
        XCTAssertEqual(data?.count, 10)
    }

    /// A feed's artwork can point anywhere; reading stops one byte past the limit.
    func testABodyOverTheLimitIsDroppedWithoutReadingTheRest() async throws {
        let bytes = Bytes(count: 1_000)
        let data = try await CappedBytes.collect(bytes, limit: 10)
        XCTAssertNil(data)
        XCTAssertEqual(bytes.read.value, 11)
    }
}

/// `count` zero bytes, counting how many were read.
private struct Bytes: AsyncSequence {
    typealias Element = UInt8
    let count: Int
    let read = Counter()

    final class Counter: @unchecked Sendable {
        var value = 0
    }

    struct AsyncIterator: AsyncIteratorProtocol {
        let count: Int
        let read: Counter
        mutating func next() async -> UInt8? {
            guard read.value < count else { return nil }
            read.value += 1
            return 0
        }
    }

    func makeAsyncIterator() -> AsyncIterator { AsyncIterator(count: count, read: read) }
}
