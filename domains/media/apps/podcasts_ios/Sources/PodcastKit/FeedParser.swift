import Foundation

/// Reads an RSS 2.0 podcast feed. Items without a playable enclosure are not
/// episodes and are dropped.
public enum FeedParser {
    public static func parse(_ data: Data) throws -> ParsedFeed {
        let root = try XMLElement.parse(data)
        guard root.name == "rss", let channel = root.child("channel") else { throw FeedError.notAFeed }
        guard let title = channel.value("title") ?? channel.value("itunes:title") else { throw FeedError.notAFeed }
        return ParsedFeed(
            title: title,
            author: channel.value("itunes:author"),
            summary: channel.value("description") ?? channel.value("itunes:summary"),
            artworkURL: URL(web: channel.child("itunes:image")?.attributes["href"])
                ?? URL(web: channel.child("image")?.value("url")),
            link: URL(web: channel.value("link")),
            episodes: channel.all("item").compactMap(episode)
        )
    }

    private static func episode(_ item: XMLElement) -> ParsedEpisode? {
        guard let enclosure = item.child("enclosure"),
              let audioURL = URL(web: enclosure.attributes["url"]) else { return nil }
        return ParsedEpisode(
            guid: item.value("guid") ?? audioURL.absoluteString,
            title: item.value("title") ?? item.value("itunes:title") ?? "Untitled",
            summary: item.value("description") ?? item.value("content:encoded") ?? item.value("itunes:summary"),
            audioURL: audioURL,
            audioType: enclosure.attributes["type"],
            audioLength: enclosure.attributes["length"].flatMap { Int64($0) }.flatMap { $0 > 0 ? $0 : nil },
            duration: item.value("itunes:duration").flatMap(FeedValues.duration),
            publishedAt: item.value("pubDate").flatMap(FeedValues.date),
            artworkURL: URL(web: item.child("itunes:image")?.attributes["href"]),
            transcripts: item.all("podcast:transcript").compactMap { t in
                guard let url = URL(web: t.attributes["url"]), let type = t.attributes["type"] else { return nil }
                return TranscriptLink(url: url, type: type, language: t.attributes["language"])
            }
        )
    }
}
