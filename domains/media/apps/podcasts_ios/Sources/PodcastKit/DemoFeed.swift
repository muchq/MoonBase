import Foundation

/// The demo's feeds: one that isn't in its library, so UI tests can preview
/// it. Every other address fails.
public struct DemoFeed: HTTPClient {
    public static let url = URL(string: "https://demo.invalid/feed.xml")!

    public init() {}

    public func send(_ request: HTTPRequest) async throws -> HTTPResponse {
        guard request.url == Self.url else { throw URLError(.cannotFindHost) }
        return HTTPResponse(status: 200, headers: [:], body: Data(Self.rss.utf8))
    }

    private static let rss = """
        <rss xmlns:itunes="http://www.itunes.com/dtds/podcast-1.0.dtd"><channel><title>Garden Hour</title>
        <itunes:author>Plot Twelve</itunes:author>
        \(["Planting Garlic", "Slugs", "What the Soil Knows"].enumerated().map { n, title in """
            <item><guid>garden-\(n)</guid><title>\(title)</title><pubDate>Mon, \(20 - n * 7) Jan 2025 08:00:00 GMT</pubDate>
            <description>Notes for \(title).</description><itunes:duration>\(1500 + n * 600)</itunes:duration>
            <enclosure url="https://demo.invalid/garden-\(n).mp3" type="audio/mpeg" length="1"/></item>
            """ }.joined())
        </channel></rss>
        """
}
