import Foundation

public struct ParsedFeed: Equatable, Sendable {
    public var title: String
    public var author: String?
    public var summary: String?
    public var artworkURL: URL?
    public var link: URL?
    public var episodes: [ParsedEpisode]

    public init(title: String, author: String? = nil, summary: String? = nil, artworkURL: URL? = nil,
                link: URL? = nil, episodes: [ParsedEpisode]) {
        self.title = title
        self.author = author
        self.summary = summary
        self.artworkURL = artworkURL
        self.link = link
        self.episodes = episodes
    }
}

public struct ParsedEpisode: Equatable, Sendable {
    public var guid: String
    public var title: String
    public var summary: String?
    public var audioURL: URL
    public var audioType: String?
    public var audioLength: Int64?
    public var duration: TimeInterval?
    public var publishedAt: Date?
    public var artworkURL: URL?
    public var transcripts: [TranscriptLink]
}

/// A `<podcast:transcript>` declaration. `type` is as declared, which is not
/// always what the file holds.
public struct TranscriptLink: Equatable, Hashable, Codable, Sendable {
    public var url: URL
    public var type: String
    public var language: String?

    public init(url: URL, type: String, language: String?) {
        self.url = url
        self.type = type
        self.language = language
    }
}

public enum FeedError: Error, Equatable {
    case malformed(String)
    case notAFeed
    case http(status: Int)
}
