import Foundation

public struct OPMLEntry: Equatable, Sendable {
    public var feedURL: URL
    public var title: String?

    public init(feedURL: URL, title: String?) {
        self.feedURL = feedURL
        self.title = title
    }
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

    /// The subscriptions as OPML 2.0, in order. OPML requires `text`, so an
    /// untitled feed is named by its URL.
    public static func export(_ entries: [OPMLEntry]) -> Data {
        let outlines = entries.map { entry in
            let title = escaped(entry.title ?? entry.feedURL.absoluteString)
            return #"    <outline type="rss" text="\#(title)" title="\#(title)" xmlUrl="\#(escaped(entry.feedURL.absoluteString))"/>"#
        }
        let lines = [#"<?xml version="1.0" encoding="utf-8"?>"#, #"<opml version="2.0">"#,
                     "  <head><title>TippyCasts</title></head>", "  <body>"] + outlines + ["  </body>", "</opml>", ""]
        return Data(lines.joined(separator: "\n").utf8)
    }

    private static func escaped(_ s: String) -> String {
        s.replacingOccurrences(of: "&", with: "&amp;").replacingOccurrences(of: "<", with: "&lt;")
            .replacingOccurrences(of: ">", with: "&gt;").replacingOccurrences(of: "\"", with: "&quot;")
    }
}
