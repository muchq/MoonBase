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

    /// One-pixel PNGs, one colour per show, as data URLs: artwork that loads
    /// without the network.
    static let covers = [
        "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAIAAACQd1PeAAAADElEQVR4nGN4kOMDAAPIAZlMwaRKAAAAAElFTkSuQmCC",
        "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAIAAACQd1PeAAAADElEQVR4nGPQz+8HAAH+AS4cYDowAAAAAElFTkSuQmCC",
        "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAIAAACQd1PeAAAADElEQVR4nGOwmlsFAAJmAVJ8Mfc/AAAAAElFTkSuQmCC",
        "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAIAAACQd1PeAAAADElEQVR4nGOI9t4OAAJiAV7QyvFgAAAAAElFTkSuQmCC",
        "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAIAAACQd1PeAAAADElEQVR4nGOQ13IBAAD5AI5H1AQBAAAAAElFTkSuQmCC",
        "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAIAAACQd1PeAAAADElEQVR4nGP4tNEEAARwAdgiEKp9AAAAAElFTkSuQmCC",
        "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAIAAACQd1PeAAAADElEQVR4nGPY6qUHAALlAS70kz1SAAAAAElFTkSuQmCC",
        "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAIAAACQd1PeAAAADElEQVR4nGPwq7UCAAIiAQa+y/rYAAAAAElFTkSuQmCC",
        "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAIAAACQd1PeAAAADElEQVR4nGMQkbMBAAC4AG8CTG4CAAAAAElFTkSuQmCC",
    ].map { URL(string: "data:image/png;base64,\($0)")! }

    public static func seed(_ library: Library, now: Date) throws {
        var folders: [String: Int64] = [:]
        for (show, cover) in zip(shows, covers) {
            let slug = show.title.lowercased().replacingOccurrences(of: " ", with: "-")
            let id = try library.addPodcast(feedURL: URL(string: "https://demo.invalid/\(slug)")!, title: show.title)
            let episodes = (1...6).map { n in
                ParsedEpisode(guid: "\(slug)-\(n)", title: "Episode \(7 - n): \(topics[(n + Int(id)) % topics.count])",
                              summary: notes(show: show.title, host: show.author), audioURL: URL(string: "https://demo.invalid/\(slug)/\(n).mp3")!,
                              audioType: "audio/mpeg", audioLength: nil, duration: TimeInterval(1200 + n * 420),
                              publishedAt: now.addingTimeInterval(-Double(n) * 86_400 * 3), artworkURL: nil, transcripts: [])
            }
            try library.apply(ParsedFeed(title: show.title, author: show.author, summary: about(show: show.title, host: show.author),
                                         artworkURL: cover, episodes: episodes),
                              to: id, validators: Validators(), at: now)
            // Part way through one, so rows and the episode sheet show how far.
            if show.title == "Night Sky",
               let started = try library.episodes(podcastID: id).first(where: { $0.guid == "\(slug)-5" }) {
                try library.savePosition(1980, episodeID: started.id)
            }
            if let lines = transcripts[show.title],
               let latest = try library.episodes(podcastID: id).first(where: { $0.guid == "\(slug)-1" }) {
                try library.saveTranscript(lines.enumerated().map { n, line in
                    Cue(start: Double(n * 9 + 4), end: Double(n * 9 + 12), text: line.text, speaker: line.speaker)
                }, episodeID: latest.id, source: .publisher)
            }
            if let name = show.folder {
                if folders[name] == nil { folders[name] = try library.createFolder(named: name) }
                try library.move(podcastID: id, to: folders[name])
            }
        }
    }

    /// What a show is about: long enough to fold, with a link, except one show's
    /// line short enough to have nothing to unfold.
    static func about(show: String, host: String) -> String {
        if show == "Slow Cooking" { return "<p>Recipes that take all afternoon.</p>" }
        return """
        <p>\(show) is a weekly conversation from \(host). Each episode takes one question and follows it \
        wherever it goes, with guests who have spent years on it &amp; listeners who wrote in.</p>
        <p>New episodes every week. Find past seasons, transcripts and corrections on \
        <a href="https://demo.invalid/about">our site</a>.</p>
        """
    }

    /// HTML, as feeds send it: paragraphs, a list, a link, entities.
    static func notes(show: String, host: String) -> String {
        """
        <p>This week on <strong>\(show)</strong>, \(host) takes listener questions &amp; follow-ups.</p>
        <ul><li>What we got wrong last time</li><li>Your mail</li></ul>
        <p>Show notes and links at <a href="https://demo.invalid/notes">demo.invalid/notes</a>.</p>
        """
    }

    private static let transcripts: [String: [(speaker: String?, text: String)]] = [
        "Night Sky": [
            ("Maya", "Welcome back to Night Sky. Tonight is all about your first telescope."),
            ("Sam", "And the first rule is: don't buy the one in the toy aisle."),
            ("Maya", "Right. Aperture matters more than magnification. Ignore the 600x on the box."),
            ("Sam", "A six-inch Dobsonian is where most of us would start."),
            ("Maya", "It's simple to set up, it holds still, and it gathers a lot of light."),
            ("Sam", "Binoculars are underrated, too. Ten by fifty will show you Jupiter's moons."),
            ("Maya", "Let your eyes adjust for twenty minutes. No phone screens."),
            ("Sam", "Red flashlight only. Your night vision is worth protecting."),
            ("Maya", "Next week, the Moon: why a half Moon beats a full one for viewing."),
        ],
        "Compile Time": [
            (nil, "This week a listener asked why their build feels like looking through a telescope backwards."),
            (nil, "Everything is tiny, far away, and takes forever to come into focus."),
            (nil, "The answer, as usual, is caching."),
        ],
    ]

    private static let topics = [
        "Where the Week Went", "Small Wins", "The Quiet Part", "Notes from the Road",
        "Listener Questions", "A Second Look", "Starting Over",
    ]
}
