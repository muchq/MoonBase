import Foundation

public struct OPMLEntry: Equatable, Sendable {
    public var feedURL: URL
    public var title: String?
}

/// Reads the feed subscriptions out of an OPML export, at any depth, in
/// document order. Repeated URLs and non-web URLs are dropped.
public enum OPML {
    public static func parse(_ data: Data) throws -> [OPMLEntry] {
        let root = try XMLElement.parse(data)
        guard root.name == "opml" else { throw FeedError.notAFeed }
        var seen = Set<URL>()
        var entries: [OPMLEntry] = []
        func visit(_ element: XMLElement) {
            for outline in element.all("outline") {
                if let url = URL(web: outline.attributes["xmlUrl"]), seen.insert(url).inserted {
                    let title = outline.attributes["title"] ?? outline.attributes["text"]
                    entries.append(OPMLEntry(feedURL: url, title: title))
                }
                visit(outline)
            }
        }
        if let body = root.child("body") { visit(body) }
        return entries
    }
}
