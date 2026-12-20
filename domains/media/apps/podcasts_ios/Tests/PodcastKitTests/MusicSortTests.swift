import XCTest
@testable import PodcastKit

final class MusicSortTests: XCTestCase {
    private func song(_ id: UInt64, _ title: String, _ artist: String, album: UInt64, track: Int,
                      added: Double, albumArtist: String? = nil) -> Song {
        Song(id: id, url: URL(fileURLWithPath: "/song"), title: title, artist: artist,
             album: "Record \(album)", albumID: album, disc: 1, track: track, duration: 120,
             dateAdded: Date(timeIntervalSince1970: added), albumArtist: albumArtist)
    }

    private var catalog: MusicCatalog {
        MusicCatalog(songs: [
            song(1, "Song 10", "B", album: 2, track: 1, added: 100, albumArtist: "Various"),
            song(2, "Song 2", "A", album: 2, track: 2, added: 400),
            song(3, "Ballad", "B", album: 10, track: 1, added: 300),
            song(4, "Song 1", "C", album: 1, track: 1, added: 100),
        ], playlists: [(10, "Z", [3, 1, 3]), (11, "A", [4]), (12, "B", [2, 4])])
    }

    func testSongSortKeepsNameOrderForTiesAndFiltersWithoutResorting() {
        let music = catalog
        XCTAssertEqual(music.songs(sortedBy: .name).map(\.id), [3, 4, 2, 1])
        let recent = music.songs(sortedBy: .recent)
        XCTAssertEqual(recent.map(\.id), [2, 3, 4, 1])
        XCTAssertEqual(recent.filter { $0.matches("Song") }.map(\.id), [2, 4, 1])
        XCTAssertEqual(music.songs(sortedBy: .artist).map(\.id), [2, 3, 1, 4])
    }

    func testAlbumUsesNewestTrackAndAlbumArtistWithoutMovingTracks() {
        let music = catalog
        XCTAssertEqual(music.groups(in: .albums).map(\.id), [1, 2, 10])
        let albums = music.groups(in: .albums, sortedBy: .recent)
        XCTAssertEqual(albums.map(\.id), [2, 10, 1])
        XCTAssertEqual(albums.first?.songs.map(\.id), [1, 2])
        XCTAssertEqual(music.groups(in: .albums, sortedBy: .artist).map(\.id), [10, 1, 2])
    }

    func testArtistsAndPlaylistsKeepDuplicateEntriesAndUsePlayableCounts() {
        let music = catalog
        XCTAssertEqual(music.groups(in: .artists, sortedBy: .recent).map(\.name), ["A", "B", "C"])
        XCTAssertEqual(music.groups(in: .artists, sortedBy: .count).map(\.name), ["B", "A", "C"])
        XCTAssertEqual(music.groups(in: .playlists).map(\.name), ["A", "B", "Z"])
        XCTAssertEqual(music.groups(in: .playlists, sortedBy: .recent).map(\.name), ["B", "Z", "A"])
        let lists = music.groups(in: .playlists, sortedBy: .count)
        XCTAssertEqual(lists.map(\.name), ["Z", "B", "A"])
        XCTAssertEqual(lists.first?.songs.map(\.id), [3, 1, 3])
    }

    func testCachedMetadataAndUpgradeFromIndexWithoutDates() throws {
        let url = URL.temporaryDirectory.appending(path: UUID().uuidString)
        defer { try? FileManager.default.removeItem(at: url) }
        let date = Date(timeIntervalSince1970: 300)
        try catalog.saveIndex(to: url, modified: date)
        let cached = try XCTUnwrap(MusicCatalog(indexAt: url, modified: date))
        XCTAssertEqual(cached.songs, catalog.songs)
        XCTAssertEqual(cached.groups(in: .albums, sortedBy: .recent).map(\.id), [2, 10, 1])
        var snapshot = try XCTUnwrap(JSONSerialization.jsonObject(with: Data(contentsOf: url)) as? [String: Any])
        var songs = try XCTUnwrap(snapshot["songs"] as? [[String: Any]])
        for index in songs.indices { songs[index].removeValue(forKey: "dateAdded") }
        snapshot["songs"] = songs
        try JSONSerialization.data(withJSONObject: snapshot).write(to: url)
        XCTAssertNil(MusicCatalog(indexAt: url, modified: date), "rescan to get dates after upgrading")
    }

    func testEachSectionRestoresItsOwnSupportedSort() throws {
        let db = try Database(path: ":memory:")
        let library = try Library(database: db)
        library.setMusicSort(.recent, for: .albums)
        library.setMusicSort(.artist, for: .songs)
        library.setMusicSort(.count, for: .playlists)
        library.setMusicSort(.count, for: .songs)
        let reopened = try Library(database: db)
        XCTAssertEqual(reopened.musicSort(for: .albums), .recent)
        XCTAssertEqual(reopened.musicSort(for: .artists), .name)
        XCTAssertEqual(reopened.musicSort(for: .songs), .artist)
        XCTAssertEqual(reopened.musicSort(for: .playlists), .count)
    }
}

extension MusicSortTests {
    func testReversingSongsKeepsTiedArtistsAndDatesInNameOrder() {
        let music = catalog
        XCTAssertEqual(music.songs(sortedBy: .name, reversed: true).map(\.id), [1, 2, 4, 3])
        XCTAssertEqual(music.songs(sortedBy: .recent, reversed: true).map(\.id), [4, 1, 3, 2])
        XCTAssertEqual(music.songs(sortedBy: .artist, reversed: true).map(\.id), [4, 3, 1, 2])
        XCTAssertEqual(music.songs(sortedBy: .name).map(\.id), [3, 4, 2, 1])
    }

    func testReversingCollectionsLeavesTrackOrderAndDuplicatesAlone() {
        let music = catalog
        XCTAssertEqual(music.groups(in: .albums, sortedBy: .name, reversed: true).map(\.id), [10, 2, 1])
        XCTAssertEqual(music.groups(in: .albums, sortedBy: .recent, reversed: true).map(\.id), [1, 10, 2])
        let albums = music.groups(in: .albums, sortedBy: .artist, reversed: true)
        XCTAssertEqual(albums.map(\.id), [2, 1, 10])
        XCTAssertEqual(albums.first?.songs.map(\.id), [1, 2])
        let artists = music.groups(in: .artists, sortedBy: .count, reversed: true)
        XCTAssertEqual(artists.map(\.name), ["A", "C", "B"])
        let playlists = music.groups(in: .playlists, sortedBy: .count, reversed: true)
        XCTAssertEqual(playlists.map(\.name), ["A", "B", "Z"])
        XCTAssertEqual(playlists.last?.songs.map(\.id), [3, 1, 3])
    }

    func testDirectionsAreIndependentOfSelectedSortAndSection() throws {
        let db = try Database(path: ":memory:")
        let library = try Library(database: db)
        try library.setSetting("music_sort_playlists", to: "Most Songs")
        XCTAssertEqual(library.musicSort(for: .playlists), .count)
        XCTAssertTrue(library.reversedMusicSorts(for: .playlists).isEmpty)
        library.setReversedMusicSorts([.recent, .artist, .count], for: .songs)
        library.setReversedMusicSorts([.count], for: .playlists)
        library.setMusicSort(.name, for: .songs)
        let reopened = try Library(database: db)
        XCTAssertEqual(reopened.reversedMusicSorts(for: .songs), [.recent, .artist])
        XCTAssertEqual(reopened.reversedMusicSorts(for: .playlists), [.count])
        XCTAssertTrue(reopened.reversedMusicSorts(for: .albums).isEmpty)
        reopened.setReversedMusicSorts([], for: .songs)
        XCTAssertTrue(library.reversedMusicSorts(for: .songs).isEmpty)
    }

    func testCountMenuTitleIsNotTheStoredRawValue() throws {
        XCTAssertEqual(MusicSort.count.rawValue, "Most Songs")
        XCTAssertEqual(MusicSort.count.title, "Song Count")
        XCTAssertEqual(MusicSort.count.direction(reversed: false), "Most Songs")
        XCTAssertEqual(MusicSort.count.direction(reversed: true), "Fewest Songs")
        XCTAssertEqual(MusicSort.name.title, "Name")
        XCTAssertEqual(MusicSort.name.direction(reversed: false), "A to Z")
        let db = try Database(path: ":memory:")
        let library = try Library(database: db)
        try library.setSetting("music_sort_playlists", to: "Song Count")
        XCTAssertEqual(library.musicSort(for: .playlists), .name)
    }
}
