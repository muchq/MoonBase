import Foundation

/// An invented library for screenshots: the app seeds it under `-demo`, so
/// UI tests need neither the network nor a user's subscriptions.
public enum DemoLibrary {
    static let shows: [(title: String, author: String, folder: String?)] = [
        ("Morning Brief", "Daily Desk", "News"),
        ("The Long Read", "Field Notes", "News"),
        ("World in Ten", "Atlas Audio", "News"),
        ("Compile Time", "Two Engineers", "Tech"),
        ("Kernel Panic", "Ops Hour", "Tech"),
        ("Dad Joke Theory", "Pun Lab", "Comedy"),
        ("Slow Cooking", "Kitchen Radio", nil),
        ("Trail Miles", "Outside Voices", nil),
        ("Night Sky", "Backyard Astronomy", nil),
    ]

    public static func seed(_ library: Library, now: Date) throws {
        var folders: [String: Int64] = [:]
        for show in shows {
            let slug = show.title.lowercased().replacingOccurrences(of: " ", with: "-")
            let id = try library.addPodcast(feedURL: URL(string: "https://demo.invalid/\(slug)")!, title: show.title)
            let episodes = (1...6).map { n in
                ParsedEpisode(guid: "\(slug)-\(n)", title: "Episode \(7 - n): \(topics[(n + Int(id)) % topics.count])",
                              summary: nil, audioURL: URL(string: "https://demo.invalid/\(slug)/\(n).mp3")!,
                              audioType: "audio/mpeg", audioLength: nil, duration: TimeInterval(1200 + n * 420),
                              publishedAt: now.addingTimeInterval(-Double(n) * 86_400 * 3), artworkURL: nil, transcripts: [])
            }
            try library.apply(ParsedFeed(title: show.title, author: show.author, episodes: episodes),
                              to: id, validators: Validators(), at: now)
            if let name = show.folder {
                if folders[name] == nil { folders[name] = try library.createFolder(named: name) }
                try library.move(podcastID: id, to: folders[name])
            }
        }
    }

    private static let topics = [
        "Where the Week Went", "Small Wins", "The Quiet Part", "Notes from the Road",
        "Listener Questions", "A Second Look", "Starting Over",
    ]
}
