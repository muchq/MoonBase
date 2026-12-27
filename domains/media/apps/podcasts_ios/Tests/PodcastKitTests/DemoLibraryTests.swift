import XCTest
@testable import PodcastKit

/// The UI tests' screenshots show this library, offline.
final class DemoLibraryTests: XCTestCase {
    func testTheDemoFeedCanBePreviewed() async throws {
        let fetcher = FeedFetcher(client: DemoFeed())
        guard case .updated(let feed, _) = try await fetcher.fetch(DemoFeed.url, validators: Validators()) else { return XCTFail("not a feed") }
        XCTAssertEqual(feed.title, "Garden Hour")
        XCTAssertEqual(feed.episodes.map(\.title), ["Planting Garlic", "Slugs", "What the Soil Knows"])
        XCTAssertEqual(feed.episodes.map(\.duration), [1500, 2100, 2700])
        XCTAssertFalse(feed.episodes.contains { $0.publishedAt == nil })
        XCTAssertFalse(DemoLibrary.shows.contains { $0.title == feed.title })
    }

    func testSeedFillsFoldersAndLeavesSomeUnfiled() throws {
        let library = try Library(database: Database(path: ":memory:"))
        try DemoLibrary.seed(library, now: Date(timeIntervalSince1970: 1_800_000_000))
        let shelf = Shelf(folders: try library.folders(), podcasts: try library.podcasts())
        XCTAssertGreaterThanOrEqual(shelf.folders.count, 2)
        XCTAssertTrue(shelf.folders.allSatisfy { !$0.podcasts.isEmpty })
        XCTAssertFalse(shelf.unfiled.isEmpty, "the Add Podcasts sheet needs candidates")
        XCTAssertFalse(try library.searchTranscripts("telescope").isEmpty, "transcript search has something to find")
        let nightSky = try library.podcasts().first { $0.title == "Night Sky" }!
        let newest = try library.episodes(podcastID: nightSky.id).max { $0.publishedAt! < $1.publishedAt! }!
        let transcript = try XCTUnwrap(try library.transcript(episodeID: newest.id), "the UI test opens the newest episode's")
        XCTAssertTrue(transcript.cues.allSatisfy { $0.speaker != nil })
        XCTAssertEqual(transcript.cues.map(\.start), transcript.cues.map(\.start).sorted())
        XCTAssertEqual(Set(transcript.cues.map(\.start)).count, transcript.cues.count)
        for podcast in try library.podcasts() {
            XCTAssertFalse(try library.episodes(podcastID: podcast.id).isEmpty, podcast.title)
        }
    }

    /// The episode sheet and rows show how far you got; the UI test opens this one.
    func testOneNightSkyEpisodeIsPartlyPlayed() throws {
        let library = try Library(database: Database(path: ":memory:"))
        try DemoLibrary.seed(library, now: Date(timeIntervalSince1970: 1_800_000_000))
        let nightSky = try library.podcasts().first { $0.title == "Night Sky" }!
        let started = try library.episodes(podcastID: nightSky.id).filter { $0.position > 0 }
        XCTAssertEqual(started.map { $0.title.prefix(9) }, ["Episode 2"])
        let episode = try XCTUnwrap(started.first)
        XCTAssertEqual(Clock.status(position: episode.position, duration: episode.duration, isPlayed: episode.isPlayed),
                       "22 min left")
    }

    func testDemoEpisodesHaveShowNotesWithALink() throws {
        let library = try Library(database: Database(path: ":memory:"))
        try DemoLibrary.seed(library, now: Date(timeIntervalSince1970: 1_800_000_000))
        let nightSky = try library.podcasts().first { $0.title == "Night Sky" }!
        let notes = try XCTUnwrap(try library.episodes(podcastID: nightSky.id).first?.summary, "the episode sheet shows them")
        XCTAssertEqual(ShowNotes.markdown(fromHTML: notes), """
            This week on Night Sky, Backyard Astronomy takes listener questions \\& follow-ups.

            • What we got wrong last time
            • Your mail

            Show notes and links at [demo.invalid/notes](https://demo.invalid/notes).
            """)
    }

    /// Data URLs, so screenshots and the artwork UI test need no network.
    func testEveryDemoPodcastHasItsOwnArtwork() throws {
        let library = try Library(database: Database(path: ":memory:"))
        try DemoLibrary.seed(library, now: Date(timeIntervalSince1970: 1_800_000_000))
        let podcasts = try library.podcasts()
        XCTAssertEqual(podcasts.count, DemoLibrary.shows.count, "every show is seeded")
        let art = podcasts.compactMap(\.artworkURL)
        XCTAssertEqual(art.count, podcasts.count)
        XCTAssertEqual(Set(art).count, art.count)
        for url in art {
            XCTAssertEqual(url.scheme, "data")
            let png = try XCTUnwrap(Data(base64Encoded: String(url.absoluteString.split(separator: ",")[1])))
            XCTAssertEqual(png.prefix(4), Data([0x89, 0x50, 0x4E, 0x47]))
        }
    }
}
