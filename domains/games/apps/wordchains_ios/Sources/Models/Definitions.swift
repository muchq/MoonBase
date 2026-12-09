import Foundation

/// What tapping a chain word shows: its WordNet definition, bundled as
/// definitions.json by //domains/games/libs/wordnet with WordNet's license,
/// or a quip for a word WordNet lacks. ENABLE accepts plenty it doesn't.
enum Definitions {
    /// The bundled file's name: BUILD's resource and app_store_test agree.
    static let fileName = "definitions.json"

    static let quips = [
        "A real word, we promise. What it means is between you and it.",
        "Definition withheld on the advice of counsel.",
        "Means exactly what you think it means. Probably.",
        "Legal in word games, mysterious everywhere else.",
        "Our lexicographers are still arguing about this one.",
        "We looked it up. It looked back.",
        "Ancient word. Its meaning fell off a ladder.",
        "Too obscure to define, not too obscure to play.",
    ]

    struct Entry: Equatable {
        let partOfSpeech: String
        let gloss: String
        /// The lemma an inflected word is defined through.
        let base: String?
    }

    struct Card: Equatable {
        let word: String
        let note: String?
        let text: String
        let known: Bool
    }

    /// word -> [part of speech, gloss] or [part of speech, gloss, base].
    static func parse(_ data: Data) -> [String: Entry]? {
        guard let raw = try? JSONDecoder().decode([String: [String]].self, from: data) else { return nil }
        return raw.compactMapValues { v in
            v.count >= 2 ? Entry(partOfSpeech: v[0], gloss: v[1], base: v.count > 2 ? v[2] : nil) : nil
        }
    }

    /// nil when the bundle has no file.
    static func load(from bundle: Bundle) -> [String: Entry]? {
        let name = (fileName as NSString).deletingPathExtension
        let ext = (fileName as NSString).pathExtension
        guard let url = bundle.url(forResource: name, withExtension: ext),
              let data = try? Data(contentsOf: url) else { return nil }
        return parse(data)
    }

    static func card(for word: String, in entries: [String: Entry], quip: () -> String) -> Card {
        let word = word.lowercased()
        guard let entry = entries[word] else {
            return Card(word: word, note: nil, text: quip(), known: false)
        }
        let note = entry.base.map { "\(entry.partOfSpeech) · form of \($0)" } ?? entry.partOfSpeech
        return Card(word: word, note: note, text: entry.gloss, known: true)
    }

    static func quip(using rng: inout some RandomNumberGenerator) -> String {
        quips.randomElement(using: &rng)!
    }
}
