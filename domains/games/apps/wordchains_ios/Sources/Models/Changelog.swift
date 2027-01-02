/// What each release changed, newest first, for About. The newest entry is
/// the app's version: a release adds its entry here.
enum Changelog {
    struct Release {
        let version: String
        let notes: [String]
    }

    static let releases: [Release] = [
        Release(version: "1.0.20", notes: ["The results screen fits on one screen."]),
        Release(version: "1.0.19", notes: ["An unfinished Daily Challenge picks up where you left it."]),
        Release(version: "1.0.18", notes: ["A daily solved the long way can show the best path."]),
        Release(version: "1.0.17", notes: ["Races say when the app needs an update."]),
        Release(version: "1.0.16", notes: ["In a race of three or more, change your mind and sit the next one out."]),
        Release(version: "1.0.15", notes: ["Next race asks the other player first.", "Race results say how it ended and why."]),
        Release(version: "1.0.14", notes: ["Definitions open above the word again."]),
        Release(version: "1.0.13", notes: ["Improved how definitions are laid out and shown."]),
        Release(version: "1.0.12", notes: ["Clearer notes here in What's new."]),
        Release(version: "1.0.11", notes: ["What's new, here in About."]),
        Release(version: "1.0.10", notes: ["Hood means a head covering.", "Opens faster."]),
        Release(version: "1.0.9", notes: ["Rate, update or share Word Chains from About."]),
        Release(version: "1.0.8", notes: ["Bunny means a rabbit."]),
        Release(version: "1.0.7", notes: ["Max means the largest possible quantity.", "Race lobby says \"Connecting…\"."]),
        Release(version: "1.0.6", notes: ["Words in a finished chain no longer get cut off with Bold Text on."]),
        Release(version: "1.0.5", notes: ["Each date's Daily Challenge is the same in every time zone."]),
        Release(version: "1.0.4", notes: ["Skip a Time Attack puzzle for 50 points.", "Tap a word to see what it means."]),
        Release(version: "1.0.3", notes: ["Races end when the first player reaches the target.", "A check marks a solved Daily Challenge."]),
        Release(version: "1.0.2", notes: ["Races use the same board and word editor as solo play."]),
        Release(version: "1.0.1", notes: ["The word field clears after each submitted word."]),
        Release(version: "1.0.0", notes: ["Quick Play, Daily Challenge, Time Attack, and races with friends."]),
    ]
}
