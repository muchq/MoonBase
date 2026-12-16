@testable import PodcastKit
import XCTest

/// How solid a folder's tile is, behind its covers.
final class FolderOpacityTests: XCTestCase {
    private func library() throws -> Library { try Library(database: Database(path: ":memory:")) }

    func testFoldersStartSolid() throws {
        XCTAssertEqual(try library().folderOpacity(), 1)
    }

    func testTheChosenOpacityIsKept() throws {
        let library = try library()
        try library.setFolderOpacity(0.4)
        XCTAssertEqual(try library.folderOpacity(), 0.4)
    }

    func testOpacityStaysBetweenClearAndSolid() throws {
        let library = try library()
        try library.setFolderOpacity(1.7)
        XCTAssertEqual(try library.folderOpacity(), 1)
        try library.setFolderOpacity(-1)
        XCTAssertEqual(try library.folderOpacity(), 0)
    }
}

/// Whether an episode's transcript goes with its download.
final class TranscriptCleanupTests: XCTestCase {
    private var library: Library!
    private var episode: Episode!

    override func setUpWithError() throws {
        library = try Library(database: Database(path: ":memory:"))
        let podcast = try library.addPodcast(feedURL: URL(string: "https://x.test/feed.xml")!, title: "Show")
        let parsed = ParsedEpisode(guid: "a", title: "a", summary: nil, audioURL: URL(string: "https://x.test/a.mp3")!,
                                   audioType: nil, audioLength: nil, duration: nil, publishedAt: nil, artworkURL: nil, transcripts: [])
        try library.apply(ParsedFeed(title: "Show", author: nil, episodes: [parsed]), to: podcast, validators: Validators(), at: Date())
        episode = try library.episodes(podcastID: podcast)[0]
        try library.saveTranscript([Cue(start: 0, end: 1, text: "heard")], episodeID: episode.id, source: .onDevice)
    }

    private func download() throws {
        try library.recordDownload(episodeID: episode.id, file: "a.mp3", bytes: 1, at: Date())
    }

    func testTranscriptsStayByDefault() throws {
        XCTAssertFalse(try library.deletesTranscriptsWithDownloads())
        try download()
        try library.removeDownload(episodeID: episode.id)
        XCTAssertNotNil(try library.transcript(episodeID: episode.id))
    }

    func testWhenOnADeletedDownloadTakesItsTranscript() throws {
        try library.setDeletesTranscriptsWithDownloads(true)
        XCTAssertTrue(try library.deletesTranscriptsWithDownloads())
        try download()
        try library.removeDownload(episodeID: episode.id)
        XCTAssertNil(try library.transcript(episodeID: episode.id))
    }

    /// A request dropped before anything downloaded deletes no file, so nothing else goes either.
    func testDroppingARequestWithNoFileKeepsTheTranscript() throws {
        try library.setDeletesTranscriptsWithDownloads(true)
        try library.removeDownload(episodeID: episode.id)
        XCTAssertNotNil(try library.transcript(episodeID: episode.id))
    }
}
