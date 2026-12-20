import XCTest
@testable import PodcastKit

final class MixedQueueTests: XCTestCase {
    private struct MissingMusic: SongLookup {
        func song(id: UInt64) -> Song? { nil }
    }

    func testPlayNextCapturesMixAndKeepsRepeatedSongs() throws {
        var mix = SoundMix([.pink: 0.6])
        let preset = try XCTUnwrap(TimedMix(mix, duration: 600))
        var queue = MixedQueue()
        queue.start([.episode(1), .song(1), .song(1)], at: 0)
        queue.enqueue(.sound(preset), next: true)
        mix.set(.pink, to: 0)
        XCTAssertEqual(queue.current, .episode(1))
        XCTAssertTrue(queue.advance(automatic: true))
        guard case let .sound(sound) = queue.current else { return XCTFail("Expected sound") }
        XCTAssertEqual(sound.duration, 600)
        XCTAssertEqual(sound.mix.level(.pink), 0.6)
        XCTAssertTrue(queue.advance(automatic: true))
        XCTAssertEqual(queue.current, .song(1))
        XCTAssertTrue(queue.advance(automatic: true))
        XCTAssertEqual(queue.index, 3)
        XCTAssertFalse(queue.advance(automatic: true))
    }

    func testRejectsSilentOrUnboundedPresets() {
        XCTAssertNil(TimedMix(SoundMix(), duration: 30))
        for duration in [0, -1, Double.nan, .infinity] {
            XCTAssertNil(TimedMix(SoundMix([.white: 1]), duration: duration))
        }
    }

    func testMissingSongsBypassRepeatOneAndStopAfterOnePass() {
        var queue = MixedQueue()
        queue.start([.song(2), .episode(3)], at: 0)
        queue.repeatMode = .one
        XCTAssertTrue(queue.skipMissingSongs(in: MissingMusic()))
        XCTAssertEqual(queue.current, .episode(3))
        queue.start([.song(2), .song(4)], at: 1)
        queue.repeatMode = .all
        XCTAssertFalse(queue.skipMissingSongs(in: MissingMusic()))
    }

    func testRepeatAllWrapsToAnAvailableTrack() {
        let song = Song(id: 1, url: URL(fileURLWithPath: "/song"), title: "Song", artist: "Artist",
                        album: "Album", albumID: 3, disc: 1, track: 1, duration: 90)
        let catalog = MusicCatalog(songs: [song], playlists: [])
        var queue = MixedQueue()
        queue.start([.song(1), .song(2)], at: 1)
        queue.repeatMode = .all
        XCTAssertTrue(queue.skipMissingSongs(in: catalog))
        XCTAssertEqual(queue.current, .song(1))
    }

    func testExistingMusicQueueFormatSurvivesRoundTrip() throws {
        let data = Data(#"{"ids":[5,7,5],"index":2,"repeatMode":"all"}"#.utf8)
        let queue = try JSONDecoder().decode(MusicQueue.self, from: data)
        XCTAssertEqual(queue.current, 5)
        XCTAssertEqual(queue.index, 2)
        XCTAssertEqual(queue.repeatMode, .all)
        let encoded = try JSONEncoder().encode(queue)
        XCTAssertEqual(try JSONSerialization.jsonObject(with: encoded) as? NSDictionary,
                       try JSONSerialization.jsonObject(with: data) as? NSDictionary)
    }
}
