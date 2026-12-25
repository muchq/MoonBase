import Foundation

public struct OPMLEntry: Equatable, Sendable {
    public var feedURL: URL
    public var title: String?
    /// The name of the folder it's in; nil is unfiled.
    public var folder: String?

    public init(feedURL: URL, title: String?, folder: String? = nil) {
        self.feedURL = feedURL
        self.title = title
        self.folder = folder
    }
}

/// What an OPML file holds.
public struct Subscriptions: Equatable, Sendable {
    /// Every folder, in order, the empty ones too.
    public var folders: [String]
    public var feeds: [OPMLEntry]

    public init(folders: [String] = [], feeds: [OPMLEntry]) {
        self.folders = folders
        self.feeds = feeds
    }
}

/// Reads the subscriptions out of an OPML export, at any depth, in document
/// order. Repeated URLs and non-web URLs are dropped. Folders are one deep: a
/// feed is in the closest named outline around it.
public enum OPML {
    public static func parse(_ data: Data) throws -> Subscriptions {
        let root = try XMLElement.parse(data)
        guard root.name == "opml" else { throw FeedError.notAFeed }
        var seen = Set<URL>()
        var found = Subscriptions(feeds: [])
        func keep(_ folder: String?) {
            if let folder, !found.folders.contains(folder) { found.folders.append(folder) }
        }
        func visit(_ element: XMLElement, in folder: String?) {
            for outline in element.all("outline") {
                if let address = outline.attributes["xmlUrl"] {
                    if let url = URL(web: address) {
                        keep(folder)
                        if seen.insert(url).inserted {
                            let title = outline.attributes["title"] ?? outline.attributes["text"]
                            found.feeds.append(OPMLEntry(feedURL: url, title: title, folder: folder))
                        }
                    }
                    visit(outline, in: folder)
                } else {
                    let name = element.name == "body" && outline.outlineName == wrapper ? nil : outline.outlineName
                    // Empty, it's a folder unless its type says it's something else.
                    if outline.children.isEmpty && outline.attributes["type"] == nil { keep(name) }
                    visit(outline, in: name ?? folder)
                }
            }
        }
        if let body = root.child("body") { visit(body, in: nil) }
        return found
    }

    /// Pocket Casts puts every feed in an outline of this name.
    private static let wrapper = "feeds"

    /// The subscriptions as OPML 2.0: each folder around its feeds, then the
    /// rest. OPML requires `text`, so an untitled feed is named by its URL.
    /// `backup` is TippyCasts' own element for the head.
    static func export(_ subscriptions: Subscriptions, backup: String = "") -> Data {
        func outlines(in folder: String?, indent: String) -> [String] {
            subscriptions.feeds.filter { $0.folder == folder }.map { feed in
                let title = escaped(feed.title ?? feed.feedURL.absoluteString)
                return #"\#(indent)<outline type="rss" text="\#(title)" title="\#(title)" xmlUrl="\#(escaped(feed.feedURL.absoluteString))"/>"#
            }
        }
        let folders = subscriptions.folders.flatMap { folder in
            [#"    <outline text="\#(escaped(folder))">"#] + outlines(in: folder, indent: "      ") + ["    </outline>"]
        }
        let lines = [#"<?xml version="1.0" encoding="utf-8"?>"#, #"<opml version="2.0">"#,
                     "  <head><title>TippyCasts</title>\(backup)</head>", "  <body>"] + folders + outlines(in: nil, indent: "    ")
            + ["  </body>", "</opml>", ""]
        return Data(lines.joined(separator: "\n").utf8)
    }

    static func escapedText(_ s: String) -> String {
        s.replacingOccurrences(of: "&", with: "&amp;").replacingOccurrences(of: "<", with: "&lt;")
            .replacingOccurrences(of: ">", with: "&gt;")
    }

    private static func escaped(_ s: String) -> String { escapedText(s).replacingOccurrences(of: "\"", with: "&quot;") }
}

private extension XMLElement {
    var outlineName: String? {
        ["title", "text"].lazy.compactMap { self.attributes[$0]?.trimmingCharacters(in: .whitespacesAndNewlines) }.first { !$0.isEmpty }
    }
}
