import Foundation

public struct HTTPRequest: Equatable, Sendable {
    public var url: URL
    public var headers: [String: String]
}

public struct HTTPResponse: Equatable, Sendable {
    public var status: Int
    public var headers: [String: String]
    public var body: Data

    public init(status: Int, headers: [String: String], body: Data) {
        self.status = status
        self.headers = headers
        self.body = body
    }
}

public protocol HTTPClient: Sendable {
    func send(_ request: HTTPRequest) async throws -> HTTPResponse
}

public enum FetchResult: Equatable, Sendable {
    case notModified
    case updated(ParsedFeed, Validators)
}

/// One conditional GET of a feed.
public struct FeedFetcher: Sendable {
    let client: HTTPClient

    public init(client: HTTPClient) { self.client = client }

    public func fetch(_ url: URL, validators: Validators) async throws -> FetchResult {
        var headers: [String: String] = [:]
        headers["If-None-Match"] = validators.etag
        headers["If-Modified-Since"] = validators.lastModified
        let response = try await client.send(HTTPRequest(url: url, headers: headers))
        if response.status == 304 { return .notModified }
        guard (200..<300).contains(response.status) else { throw FeedError.http(status: response.status) }
        let header = { (name: String) in
            response.headers.first { $0.key.caseInsensitiveCompare(name) == .orderedSame }?.value
        }
        return .updated(try FeedParser.parse(response.body),
                        Validators(etag: header("ETag"), lastModified: header("Last-Modified")))
    }
}

public struct RefreshReport: Equatable, Sendable {
    public var newEpisodes = 0
    public var failed: [Int64] = []
}

/// Fetches feeds into the library. Fetches run concurrently; every write
/// happens on the caller's task, so the library sees one writer.
public final class Refresher {
    private let library: Library
    private let fetcher: FeedFetcher
    private let now: () -> Date

    public init(library: Library, client: HTTPClient, now: @escaping () -> Date = Date.init) {
        self.library = library
        self.fetcher = FeedFetcher(client: client)
        self.now = now
    }

    /// Returns the number of new episodes.
    @discardableResult
    public func refresh(podcastID: Int64) async throws -> Int {
        guard let podcast = try library.podcast(id: podcastID) else { return 0 }
        return try store(await fetcher.fetch(podcast.feedURL, validators: podcast.validators), podcastID)
    }

    /// Fetches a feed, then adds it: one that fails to load changes nothing.
    public func subscribe(feedURL: URL) async throws -> Int64 {
        // Unconditionally: the point is to load it now.
        let result = try await fetcher.fetch(feedURL, validators: Validators())
        return try library.transaction {
            let id = try library.addPodcast(feedURL: feedURL, title: nil)
            _ = try store(result, id)
            return id
        }
    }

    public func refreshAll(maxConcurrent: Int = 8) async -> RefreshReport {
        let podcasts = (try? library.podcasts()) ?? []
        var report = RefreshReport()
        await withTaskGroup(of: (Int64, Result<FetchResult, Error>).self) { group in
            var pending = podcasts.makeIterator()
            func launch() {
                guard let p = pending.next() else { return }
                let (fetcher, url, validators) = (self.fetcher, p.feedURL, p.validators)
                group.addTask {
                    do { return (p.id, .success(try await fetcher.fetch(url, validators: validators))) }
                    catch { return (p.id, .failure(error)) }
                }
            }
            for _ in 0..<max(1, maxConcurrent) { launch() }
            while let (id, result) = await group.next() {
                launch()
                do { report.newEpisodes += try store(result.get(), id) }
                catch { report.failed.append(id) }
            }
        }
        report.failed.sort()
        return report
    }

    private func store(_ result: FetchResult, _ podcastID: Int64) throws -> Int {
        switch result {
        case .notModified:
            try library.markRefreshed(podcastID: podcastID, at: now())
            return 0
        case .updated(let feed, let validators):
            return try library.apply(feed, to: podcastID, validators: validators, at: now())
        }
    }
}
