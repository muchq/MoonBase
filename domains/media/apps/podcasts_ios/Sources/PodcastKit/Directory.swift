import Foundation
import Observation

/// What the search box holds: words to search for, a feed to open, or a
/// link to a show in Apple Podcasts.
public enum SearchInput: Equatable, Sendable {
    case terms(String)
    case feed(URL)
    case applePodcast(id: Int64)

    public init?(_ text: String) {
        let trimmed = text.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !trimmed.isEmpty else { return nil }
        guard let url = URL(web: trimmed) else {
            self = .terms(trimmed)
            return
        }
        if url.host?.lowercased() == "podcasts.apple.com",
           let last = url.pathComponents.last, last.hasPrefix("id"), let id = Int64(last.dropFirst(2)) {
            self = .applePodcast(id: id)
        } else {
            self = .feed(url)
        }
    }
}

extension SearchInput {
    /// Whether an edit to the search field opens a link at once: a paste
    /// does. A typed link is valid long before it's finished, so a keystroke
    /// or a deletion doesn't; Return opens it.
    public static func opensAsEdited(from old: String, to new: String) -> Bool {
        switch SearchInput(new) {
        case .feed, .applePodcast:
            let keystroke = new.count == old.count + 1 && new.hasPrefix(old)
            return !keystroke && !old.hasPrefix(new)
        case .terms, nil:
            return false
        }
    }
}

public struct SearchResult: Identifiable, Equatable, Sendable {
    public var id: Int64
    public var title: String
    public var author: String?
    public var feedURL: URL
    public var artworkURL: URL?
    public var episodeCount: Int?
}

/// Apple's public podcast directory (the iTunes Search API). No key; Apple
/// rate-limits it to roughly 20 requests a minute per address.
public struct PodcastDirectory: Sendable {
    let client: HTTPClient

    public init(client: HTTPClient) { self.client = client }

    /// Shows whose feed can be subscribed to, in Apple's order, one per feed.
    public func search(_ term: String, limit: Int = 25) async throws -> [SearchResult] {
        try await get(Self.searchURL(term: term, limit: limit))
    }

    public func lookup(id: Int64) async throws -> SearchResult? {
        try await get(URL(string: "https://itunes.apple.com/lookup?entity=podcast&id=\(id)")!).first
    }

    static func searchURL(term: String, limit: Int) -> URL {
        // Stricter than .urlQueryAllowed, which leaves & + = in place.
        let allowed = CharacterSet.alphanumerics.union(CharacterSet(charactersIn: "-._~"))
        let encoded = term.addingPercentEncoding(withAllowedCharacters: allowed) ?? ""
        return URL(string: "https://itunes.apple.com/search?media=podcast&entity=podcast&limit=\(limit)&term=\(encoded)")!
    }

    private struct Response: Decodable {
        struct Item: Decodable {
            var collectionId: Int64?
            var collectionName: String?
            var artistName: String?
            var feedUrl: String?
            var artworkUrl600: String?
            var artworkUrl100: String?
            var trackCount: Int?
        }
        var results: [Item]
    }

    private func get(_ url: URL) async throws -> [SearchResult] {
        let response = try await client.send(HTTPRequest(url: url, headers: [:]))
        guard (200..<300).contains(response.status) else { throw FeedError.http(status: response.status) }
        let items = try JSONDecoder().decode(Response.self, from: response.body).results
        var seen = Set<URL>()
        return items.compactMap { item in
            guard let id = item.collectionId, let title = item.collectionName,
                  let feed = URL(web: item.feedUrl), seen.insert(feed).inserted else { return nil }
            return SearchResult(id: id, title: title, author: item.artistName, feedURL: feed,
                                artworkURL: URL(web: item.artworkUrl600) ?? URL(web: item.artworkUrl100),
                                episodeCount: item.trackCount)
        }
    }
}

/// The directory search's state. Each run supersedes the last: a slower earlier
/// response never replaces a later one.
@MainActor
@Observable
public final class Search {
    public enum State: Equatable {
        case idle
        case searching
        case results([SearchResult])
        /// Go straight to this feed: it was pasted, or an Apple link named it.
        case openFeed(URL)
        case failed(String)

        public var results: [SearchResult]? {
            if case .results(let results) = self { return results }
            return nil
        }
    }

    public private(set) var state: State = .idle
    @ObservationIgnored private let directory: PodcastDirectory
    @ObservationIgnored private var generation = 0

    public init(directory: PodcastDirectory) {
        self.directory = directory
    }

    public func run(_ text: String) async {
        generation += 1
        let mine = generation
        guard let input = SearchInput(text) else {
            state = .idle
            return
        }
        let next: State
        switch input {
        case .feed(let url):
            next = .openFeed(url)
        case .terms(let terms):
            state = .searching
            do { next = .results(try await directory.search(terms)) }
            catch where Self.isCancellation(error) { return }
            catch { next = .failed("Search isn't working right now.") }
        case .applePodcast(let id):
            state = .searching
            do {
                next = try await directory.lookup(id: id).map { .openFeed($0.feedURL) }
                    ?? .failed("That show isn't in Apple's directory, or has no public feed.")
            } catch where Self.isCancellation(error) {
                return
            } catch {
                next = .failed("Search isn't working right now.")
            }
        }
        if mine == generation { state = next }
    }

    /// A newer keystroke cancelled this search; the newer one owns the state.
    private static func isCancellation(_ error: Error) -> Bool {
        error is CancellationError || (error as? URLError)?.code == .cancelled
    }
}
